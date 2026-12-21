-- Part of the Krolmeister Project (2019-2026).
-- ── the puzzle kit's kinds ──────────────────────────────────────────────────
-- Each kind gives the parts it draws (R.puzzle_kinds[kind].parts(p): ids, boxes in the scene's points, the kit's
-- own drawing, what a click does, and the states it knows: lit, selected, correct), and may have enter(p), tick(p,
-- ms), reset(p) and under(p, parts by id) (drawn on the `parts` layer under the parts). Every part goes through the
-- shared part model (08_puzzles.lua), so a layout, looks, press behavior and sounds work alike for all.
local P = R.scene_point

-- A row of a match puzzle: the control's face, tinted by its state (correct: the success color; picked: the mark).
function R.match_row(look, on, bx, by, bw, bh)
    local T = R.theme
    local sx, sy = R.area.x + bx, R.area.y + by
    if look.color then
        R.fill(sx, sy, bw, bh, look.color)
    else
        R.ui.box(sx, sy, bw, bh, T.radius_control, on.hover and T.control_hover or T.control, T.control_line, T.line_thin)
        if on.correct then R.ui.box(sx, sy, bw, bh, T.radius_control, R.color(T.success, 80)) end
        if on.selected then R.ui.box(sx, sy, bw, bh, T.radius_control, R.color(T.mark, 80), T.mark, T.line_thick) end
    end
    R.text(look.label, sx + 8, sy, bw - 16, bh, look.size or 15, look.text_color or T.control_text, -1, 0, false, true)
end

local function symbols_of(def)
    local s = def.symbols or "0123456789"
    if type(s) == "table" then return s end
    local out = {}
    for ch in tostring(s):gmatch(".") do out[#out + 1] = ch end
    return out
end

local function piece_label(piece) return type(piece) == "table" and (piece.label or piece.id) or tostring(piece) end
local function piece_id(piece) return type(piece) == "table" and (piece.id or piece.label) or tostring(piece) end

-- A code puzzle's answer as a list of symbols (nil for an answer given as a function).
local function answer_list(def)
    local answer = def.answer
    if type(answer) == "function" or answer == nil then return nil end
    local list = {}
    if type(answer) == "table" then
        for i, v in ipairs(answer) do list[i] = tostring(v) end
    else
        for ch in tostring(answer):gmatch(".") do list[#list + 1] = ch end
    end
    return list
end

-- A code puzzle's answer as symbol numbers, one a dial (nil for an answer given as a function).
function R.code_answer(p)
    local list = answer_list(p.def)
    if not list then return nil end
    local syms = symbols_of(p.def)
    local out = {}
    for i, want in ipairs(list) do
        for k, sym in ipairs(syms) do
            if tostring(sym) == want then
                out[i] = k
                break
            end
        end
        if not out[i] then return nil end
    end
    return out
end

-- Whether symbols entered (a list) are the answer: by the answer's function, or as the answer's text.
local function code_right(def, entered)
    local answer = def.answer
    if type(answer) == "function" then return answer(table.concat(entered), entered) end
    if type(answer) == "table" then return table.concat(answer) == table.concat(entered) end
    return tostring(answer) == table.concat(entered)
end

-- Every part whose id begins so, released (unless locked).
local function release_family(p, prefix)
    for id, ps in pairs(p.state.parts) do
        if id:sub(1, #prefix) == prefix and not ps.locked then ps.down, ps.release_at = false, nil end
    end
end

-- ── code: dials, each turned through its symbols, then tried; or (input = "keys") a keypad ──
-- Dials: `wrap` (false: a dial stops at its ends), `turn` ("arrows": up and down arrows; "face": a click on the
-- dial turns it on; "drag": dragged up or down), `reverse` (up turns back), `drag_step` (points a symbol), `check`
-- ("try": a Try button; "auto": solved as soon as every dial is right), `given`, `tolerance`.
-- Keys: `keys` (symbols, or pieces with `symbol`, `label` and any part fields), `columns`, `key_w`, `key_h`, `gap`,
-- `display` (false: none), `mask` (true or a character: what is typed shown hidden), `clear` and `enter` (false:
-- none; with `enter = false` the code is tried as soon as `length` symbols are typed), `given` (the first n typed and
-- kept). A sticky key types its symbol as it goes down and takes it back as it comes up. A wrong code clears what
-- was typed (after reset_after_ms, if given). Typing on the keyboard presses the keys of those symbols; Enter tries,
-- Backspace takes the last back.
local function code_dials_right(p, n)
    local syms = symbols_of(p.def)
    if (p.def.tolerance or 0) > 0 then
        -- (tolerance = n: a dial within n symbols of the right one counts as right.)
        local want = R.code_answer(p)
        local right = want ~= nil and #want == n
        for i = 1, n do
            if right and math.abs(p.state.dials[i] - want[i]) > p.def.tolerance then right = false end
        end
        return right
    end
    local entered = {}
    for i = 1, n do entered[i] = syms[p.state.dials[i]] end
    return code_right(p.def, entered)
end

local function code_key_symbol(k)
    if type(k) == "table" then return tostring(k.symbol or k.id or k.label) end
    return tostring(k)
end

local function code_typed_max(def)
    if def.length then return def.length end
    local list = answer_list(def)
    return list and #list or nil
end

local function code_try_keys(p)
    if code_right(p.def, p.state.typed) then
        p.solve()
    else
        p.wrong()
        if not p.def.reset_after_ms then p.reset() end
    end
end

local function code_type(p, sym)
    local max = code_typed_max(p.def)
    if max and #p.state.typed >= max then return end
    p.state.typed[#p.state.typed + 1] = sym
    if p.def.enter == false and max and #p.state.typed >= max then code_try_keys(p) end
end

local function code_given_typed(p)
    local out, list = {}, answer_list(p.def) or {}
    for i = 1, math.min(#list, p.def.given or 0) do out[i] = list[i] end
    return out
end

local function code_dial_parts(p)
    local def, st, a = p.def, p.state, R.area
    local syms = symbols_of(def)
    local n = #st.dials
    local dw, gap = 64, 14
    local total = n * dw + (n - 1) * gap
    local x0, y0 = math.floor((a.w - total) / 2), math.floor(a.h / 2) - 60
    local turn = def.turn or "arrows"
    local out = {}
    local function step(i, dir)
        return function()
            if st.fixed[i] then return end
            local v = st.dials[i] + (def.reverse and -dir or dir)
            if def.wrap == false then v = math.max(1, math.min(#syms, v)) else v = (v - 1) % #syms + 1 end
            st.dials[i] = v
            if def.check == "auto" and code_dials_right(p, n) then p.solve() end
        end
    end
    for i = 1, n do
        local x = x0 + (i - 1) * (dw + gap)
        out[#out + 1] = { id = "dial:" .. i, x = x, y = y0 + 40, w = dw, h = 80, correct = st.fixed[i], label = syms[st.dials[i]] or "?",
            act = (turn == "face" and not st.fixed[i]) and step(i, 1) or nil,
            draw = function(look, on, bx, by, bw, bh)
                neo.draw.fill(bx, by, bw, bh, look.color or R.theme.surface)
                neo.draw.frame(bx, by, bw, bh, R.theme.control_line, 2)
                neo.draw.text(look.label, bx, by, bw, bh, look.size or 40, look.text_color or R.theme.text, 0, true)
            end,
            -- (A fixed dial: a green frame.)
            marks = function(look, on, bx, by, bw, bh)
                if on.correct then neo.draw.frame(bx - 3, by - 3, bw + 6, bh + 6, R.theme.success, 2) end
            end }
        if not st.fixed[i] and turn == "arrows" then
            out[#out + 1] = { id = "up:" .. i, x = x, y = y0, w = dw, h = 34, act = step(i, 1),
                draw = function(look, on, bx, by, bw, bh)
                    neo.draw.poly({ bx + bw / 2, by + 4, bx + bw - 10, by + 30, bx + 10, by + 30 }, look.color or ((on.hover or on.pressed) and R.theme.scene_title or R.theme.scene_text), true, 1)
                end }
            out[#out + 1] = { id = "down:" .. i, x = x, y = y0 + 126, w = dw, h = 34, act = step(i, -1),
                draw = function(look, on, bx, by, bw, bh)
                    neo.draw.poly({ bx + 10, by + 4, bx + bw - 10, by + 4, bx + bw / 2, by + 30 }, look.color or ((on.hover or on.pressed) and R.theme.scene_title or R.theme.scene_text), true, 1)
                end }
        end
    end
    if def.check ~= "auto" then
        out[#out + 1] = { id = "try", x = math.floor(a.w / 2) - 60, y = y0 + 178, w = 120, h = 34, label = def.try_label or R.say_text("try"),
            draw = R.button_part_face,
            act = function() if code_dials_right(p, n) then p.solve() else p.wrong() end end }
    end
    return out
end

local function code_key_parts(p)
    local def, st, a = p.def, p.state, R.area
    local keys = def.keys or symbols_of(def)
    local cols = def.columns or 3
    local kw, kh, gap = def.key_w or 64, def.key_h or 64, def.gap or 12
    local rows = math.ceil(#keys / cols)
    local gw = cols * kw + (cols - 1) * gap
    local gh = rows * kh + (rows - 1) * gap
    local shown_display = def.display ~= false
    local buttons = (def.clear ~= false and 1 or 0) + (def.enter ~= false and 1 or 0)
    local total = (shown_display and 72 or 0) + gh + (buttons > 0 and 60 or 0)
    local x0, y0 = math.floor((a.w - gw) / 2), math.floor((a.h - total) / 2) + 20
    local out = {}
    local y = y0
    if shown_display then
        out[#out + 1] = { id = "display", x = x0, y = y, w = gw, h = 56,
            draw = function(look, on, bx, by, bw, bh)
                neo.draw.fill(bx, by, bw, bh, look.color or { 20, 26, 22 })
                neo.draw.frame(bx, by, bw, bh, R.theme.control_line, 2)
                local text = table.concat(st.typed)
                if def.mask then text = string.rep(type(def.mask) == "string" and def.mask or "*", #st.typed) end
                local sx, sy = P(bx, by)
                R.text(text, sx, sy, bw, bh, look.size or 36, look.text_color or { 170, 230, 170 }, 0, 0, true, false)
            end }
        y = y + 72
    end
    for k, key in ipairs(keys) do
        local sym = code_key_symbol(key)
        local col, row = (k - 1) % cols, math.floor((k - 1) / cols)
        local t = { id = "key:" .. k, x = x0 + col * (kw + gap), y = y + row * (kh + gap), w = kw, h = kh,
            label = type(key) == "table" and (key.label or sym) or sym,
            act = function(_, part, down)
                if part.press == "sticky" and not down then
                    for i = #st.typed, #code_given_typed(p) + 1, -1 do
                        if st.typed[i] == sym then
                            table.remove(st.typed, i)
                            break
                        end
                    end
                    return
                end
                code_type(p, sym)
            end,
            draw = function(look, on, bx, by, bw, bh)
                local sink = on.pressed and 2 or 0
                local T = R.theme
                local face = look.color and R.color(look.color) or (on.hover and T.control_hover or T.control)
                if look.color and on.hover then face = R.shade(face, 1.3) end
                if on.pressed then face = R.shade(face, 0.75) end
                local sx, sy = P(bx, by + sink)
                R.ui.box(sx, sy, bw, bh - sink, T.radius_control, face, on.hover and T.accent or T.control_line, T.line_thin)
                R.text(look.label or sym, sx, sy, bw, bh - sink, look.size or 26, look.text_color or T.control_text, 0, 0, true, false)
            end }
        if type(key) == "table" then
            for _, f in ipairs({ "picture", "frame", "warp", "color", "shape", "press", "release_ms", "sounds", "looks", "pressed_look", "layer" }) do
                if key[f] ~= nil then t[f] = key[f] end
            end
        end
        out[#out + 1] = t
    end
    y = y + gh + 16
    local bw = buttons == 2 and math.floor((gw - gap) / 2) or gw
    local bx = x0
    if def.clear ~= false then
        out[#out + 1] = { id = "clear", x = bx, y = y, w = bw, h = 44, label = R.say_text("clear"), draw = R.button_part_face,
            act = function()
                st.typed = code_given_typed(p)
                release_family(p, "key:")
            end }
        bx = bx + bw + gap
    end
    if def.enter ~= false then
        out[#out + 1] = { id = "enter", x = bx, y = y, w = bw, h = 44, label = def.try_label or R.say_text("enter"), draw = R.button_part_face,
            act = function() code_try_keys(p) end }
    end
    return out
end

R.puzzle_kinds.code = {
    enter = function(p)
        if p.def.input == "keys" then
            p.state.typed = code_given_typed(p)
            return
        end
        local n = p.def.length or (type(p.def.answer) == "table" and #p.def.answer) or #tostring(p.def.answer or "0000")
        p.state.dials, p.state.fixed = {}, {}
        for i = 1, n do p.state.dials[i] = 1 end
        -- (given = n: the first n dials set right, and fixed.)
        local want = R.code_answer(p)
        for i = 1, math.min(n, p.def.given or 0) do
            if want and want[i] then
                p.state.dials[i] = want[i]
                p.state.fixed[i] = true
            end
        end
    end,
    parts = function(p)
        if p.def.input == "keys" then return code_key_parts(p) end
        return code_dial_parts(p)
    end,
    reset = function(p)
        if p.def.input == "keys" then p.state.typed = code_given_typed(p) end
    end,
    tick = function(p)
        local def, st = p.def, p.state
        if def.input == "keys" then
            local input = R.input or {}
            for ch in tostring(input.typed or ""):gmatch(".") do
                for id, part in pairs(p.by_id) do
                    if id:sub(1, 4) == "key:" and part.act and tostring(code_key_symbol((def.keys or symbols_of(def))[tonumber(id:sub(5))] or "")):lower() == ch:lower() then
                        R.press_part(p, part)
                        break
                    end
                end
            end
            for _, key in ipairs(input.keys or {}) do
                if key == 8 and #st.typed > #code_given_typed(p) then table.remove(st.typed) end
                if key == 13 and def.enter ~= false and not R.caption then code_try_keys(p) end
            end
            return
        end
        if (def.turn or "arrows") ~= "drag" then return end
        -- (Dragging a dial: a symbol for every drag_step points up or down.)
        local ptr, syms = p.pointer, symbols_of(def)
        if ptr.pressed then
            st.drag = nil
            for i = 1, #st.dials do
                local d = p.by_id["dial:" .. i]
                if d and not st.fixed[i] and ptr.x >= d.x and ptr.x < d.x + d.w and ptr.y >= d.y and ptr.y < d.y + d.h then st.drag = { i = i, done = 0 } end
            end
        end
        if st.drag and (ptr.down or ptr.released) and ptr.from_y then
            local want = math.floor((ptr.from_y - ptr.y) / (def.drag_step or 24) + 0.5)
            while st.drag.done ~= want do
                local dir = want > st.drag.done and 1 or -1
                st.drag.done = st.drag.done + dir
                local i = st.drag.i
                local v = st.dials[i] + (def.reverse and -dir or dir)
                if def.wrap == false then v = math.max(1, math.min(#syms, v)) else v = (v - 1) % #syms + 1 end
                st.dials[i] = v
            end
            if def.check == "auto" and code_dials_right(p, #st.dials) then p.solve() end
        end
        if ptr.released or not ptr.down then st.drag = nil end
    end,
}

-- ── order: pieces in slots; a click picks one, a second moves it ──
-- `move` ("swap": the two change places; "slide": the piece picked goes to the slot clicked, those between moving
-- along), `lock_right` (a piece in its right slot stays), `check` ("auto": solved once in order; "try": a Try
-- button), `show_correct` (pieces in their right slots show as correct), `given`, `shuffle`, `start`,
-- `piece_height`. Slots are the parts `slot:N` (clicked as `piece:N`); `layout["piece:ID"]` gives a piece its look
-- wherever it lies.
local function order_right(p, slot)
    local want = (p.def.answer or {})[slot]
    local piece = (p.def.pieces or {})[p.state.order[slot]]
    return want ~= nil and (piece_id(piece) == want or piece_label(piece) == want)
end

local function order_all_right(p)
    for i in ipairs(p.def.answer or {}) do
        if not order_right(p, i) then return false end
    end
    return true
end

R.puzzle_kinds.order = {
    enter = function(p)
        local pieces = p.def.pieces or {}
        p.state.order = {}
        for i = 1, #pieces do p.state.order[i] = i end
        if p.def.start then
            for i, at in ipairs(p.def.start) do p.state.order[i] = at end
        elseif p.def.shuffle ~= false then
            for i = #pieces, 2, -1 do
                local j = math.random(1, i)
                p.state.order[i], p.state.order[j] = p.state.order[j], p.state.order[i]
            end
        end
        -- (given = n: the first n places hold their right pieces from the start, fixed.)
        p.state.fixed = {}
        local o = p.state.order
        for slot = 1, math.min(#pieces, p.def.given or 0) do
            local want = (p.def.answer or {})[slot]
            for at = 1, #o do
                local piece = pieces[o[at]]
                if want ~= nil and (piece_id(piece) == want or piece_label(piece) == want) then
                    o[slot], o[at] = o[at], o[slot]
                    p.state.fixed[slot] = true
                    break
                end
            end
        end
    end,
    parts = function(p)
        local def, st, a = p.def, p.state, R.area
        local pieces = def.pieces or {}
        local n = #pieces
        local pw = math.min(110, math.floor((a.w - 60) / math.max(1, n)) - 10)
        local ph = def.piece_height or 110
        local total = n * pw + (n - 1) * 10
        local x0, y0 = math.floor((a.w - total) / 2), math.floor((a.h - ph) / 2)
        local out = {}
        for slot = 1, n do
            local piece = pieces[st.order[slot]]
            out[#out + 1] = { id = "slot:" .. slot, key = "piece:" .. slot, also = { "piece:" .. piece_id(piece) },
                x = x0 + (slot - 1) * (pw + 10), y = y0, w = pw, h = ph, label = piece_label(piece),
                selected = st.picked == slot, correct = st.fixed[slot] or (def.show_correct and order_right(p, slot)),
                draw = function(look, on, bx, by, bw, bh)
                    local pic = type(piece) == "table" and piece.picture
                    if not (pic and neo.draw.picture(pic, bx, by, bw, bh)) then
                        neo.draw.shape(type(piece) == "table" and piece.shape or "panel", bx, by, bw, bh,
                            look.color or (type(piece) == "table" and piece.color) or "sand", look.label)
                    end
                end,
                marks = function(look, on, bx, by, bw, bh)
                    if on.selected or on.hover then neo.draw.frame(bx - 3, by - 3, bw + 6, bh + 6, on.selected and R.theme.mark or R.theme.scene_text, 3) end
                    if on.correct then neo.draw.frame(bx - 3, by - 3, bw + 6, bh + 6, R.theme.success, 2) end
                end,
                act = function()
                    if st.fixed[slot] then return end
                    if not st.picked then
                        st.picked = slot
                        return
                    end
                    local o = st.order
                    local before = {}
                    for i, v in ipairs(o) do before[i] = v end
                    if def.move == "slide" then
                        table.insert(o, slot, table.remove(o, st.picked))
                        -- (A slide that would move a fixed piece is not made.)
                        for i in pairs(st.fixed) do
                            if o[i] ~= before[i] then
                                for k, v in ipairs(before) do o[k] = v end
                                break
                            end
                        end
                    else
                        o[st.picked], o[slot] = o[slot], o[st.picked]
                    end
                    st.picked = nil
                    if def.lock_right then
                        for i = 1, n do
                            if order_right(p, i) then st.fixed[i] = true end
                        end
                    end
                    if def.check ~= "try" and order_all_right(p) then p.solve() end
                end }
        end
        if def.check == "try" then
            out[#out + 1] = { id = "try", x = math.floor(a.w / 2) - 60, y = y0 + ph + 30, w = 120, h = 34, label = def.try_label or R.say_text("try"),
                draw = R.button_part_face, act = function() if order_all_right(p) then p.solve() else p.wrong() end end }
        end
        return out
    end,
    reset = function(p) p.state.picked = nil end,
}

-- ── match: a column on the left and one on the right; a click on each joins them, if they belong together ──
-- `many` (a right one may take several on the left), `on_wrong` ("keep": the joined stay; "clear": a wrong pair
-- undoes every pair not given), `line_color`, `line_width`, `given`. Parts `left:N` and `right:N`, placed anywhere:
-- the line joining a pair runs between their boxes.
R.puzzle_kinds.match = {
    enter = function(p)
        p.state.joined, p.state.given = {}, {}
        -- (given = n: the first n on the left joined to theirs from the start.)
        local left, right = p.def.left or {}, p.def.right or {}
        for li = 1, math.min(#left, p.def.given or 0) do
            local want = p.def.pairs and p.def.pairs[piece_id(left[li])]
            for ri, item in ipairs(right) do
                if want ~= nil and (piece_id(item) == want or piece_label(item) == want) then
                    p.state.joined[li] = ri
                    p.state.given[li] = true
                    break
                end
            end
        end
    end,
    parts = function(p)
        local def, st, a = p.def, p.state, R.area
        local left, right = def.left or {}, def.right or {}
        local rowH = math.min(48, math.floor((a.h - 110) / math.max(1, math.max(#left, #right))))
        local y0 = 80
        local lx, rx, w = 60, a.w - 60 - 200, 200
        local function row_y(i) return y0 + (i - 1) * (rowH + 6) end
        local out = {}
        for i, item in ipairs(left) do
            local done = st.joined[i] ~= nil
            out[#out + 1] = { id = "left:" .. i, x = lx, y = row_y(i), w = w, h = rowH, label = piece_label(item),
                correct = done, selected = st.picked == i,
                draw = function(look, on, bx, by, bw, bh)
                    R.match_row(look, on, bx, by, bw, bh)
                end,
                act = not done and function() st.picked = i end or nil }
        end
        local taken = {}
        for _, r in pairs(st.joined) do taken[r] = true end
        for i, item in ipairs(right) do
            local done = taken[i]
            out[#out + 1] = { id = "right:" .. i, x = rx, y = row_y(i), w = w, h = rowH, label = piece_label(item), correct = done,
                draw = function(look, on, bx, by, bw, bh)
                    R.match_row(look, on, bx, by, bw, bh)
                end,
                act = (not done or def.many) and function()
                    local li = st.picked
                    if not li then return end
                    st.picked = nil
                    local want = def.pairs and def.pairs[piece_id(left[li])]
                    if want == piece_id(item) or want == piece_label(item) then
                        st.joined[li] = i
                        local count = 0
                        for _ in pairs(st.joined) do count = count + 1 end
                        if count >= #left then p.solve() end
                    else
                        if def.on_wrong == "clear" then
                            for k in pairs(st.joined) do
                                if not st.given[k] then st.joined[k] = nil end
                            end
                        end
                        p.wrong()
                    end
                end or nil }
        end
        return out
    end,
    -- (The lines joining pairs, between the middles of their boxes, under the boxes.)
    under = function(p, by)
        for li, ri in pairs(p.state.joined) do
            local l, r = by["left:" .. li], by["right:" .. ri]
            if l and r and not l.hidden and not r.hidden then
                neo.draw.line(l.x + l.w / 2, l.y + l.h / 2, r.x + r.w / 2, r.y + r.h / 2, p.def.line_color or R.theme.success, p.def.line_width or 3)
            end
        end
    end,
    reset = function(p) p.state.picked = nil end,
}

-- ── sequence: buttons pressed in the order of `steps` (a button may come more than once) ──
-- `show` (false: the order is not shown; it is clued elsewhere), `show_ms`, `time_ms` (and `late_text`),
-- `on_wrong_press` ("restart": said wrong, and shown again or begun again; "flash": no words, the parts flash and it
-- begins again; "fail": said wrong, and the puzzle is left), `tolerance`, `length`. Parts `button:ID` (lit while
-- shown, and a moment when pressed) and `timebar`.
local function sequence_again(p)
    local st = p.state
    st.at, st.clock = 1, 0
    st.phase = p.def.show == false and "play" or "show"
end

R.puzzle_kinds.sequence = {
    enter = function(p)
        p.state.phase, p.state.at, p.state.clock = "show", 1, 0
        if p.def.show == false then p.state.phase = "play" end
        -- (length = n: only the first n steps are shown and asked.)
        local steps = p.def.steps or {}
        if p.def.length and p.def.length < #steps then
            local fewer = {}
            for i = 1, p.def.length do fewer[i] = steps[i] end
            local own = {}
            for k, v in pairs(p.def) do own[k] = v end
            p.def = own
            p.def.steps = fewer
        end
    end,
    tick = function(p, ms)
        local st, def = p.state, p.def
        st.clock = st.clock + ms
        if st.phase == "show" then
            if st.clock >= (def.show_ms or 700) then
                st.clock = 0
                st.at = st.at + 1
                if st.at > #(def.steps or {}) then st.phase, st.at, st.clock = "play", 1, 0 end
            end
        elseif st.phase == "play" and def.time_ms and not neo.relaxed() and st.clock >= def.time_ms then
            p.wrong(def.late_text or R.say_text("time_up"))
            sequence_again(p)
        end
    end,
    parts = function(p)
        local st, def, a = p.state, p.def, R.area
        local buttons = def.buttons or {}
        local n = #buttons
        local bw = math.min(110, math.floor((a.w - 60) / math.max(1, n)) - 12)
        local total = n * bw + (n - 1) * 12
        local x0, y0 = math.floor((a.w - total) / 2), math.floor(a.h / 2) - bw / 2
        local lit = st.phase == "show" and st.clock < (def.show_ms or 700) * 0.7 and (def.steps or {})[st.at] or nil
        local out = {}
        for i, b in ipairs(buttons) do
            local id = piece_id(b)
            local t = { id = "button:" .. id, x = x0 + (i - 1) * (bw + 12), y = y0, w = bw, h = bw, lit = lit == id, label = piece_label(b),
                color = type(b) == "table" and b.color or id,
                draw = function(look, on, bx, by, bw2, bh)
                    local color = look.color
                    local bright = on.lit or on.pressed
                    neo.draw.circle(bx + bw2 / 2, by + bh / 2, bw2 / 2 - 4, bright and R.shade(color, 1.6) or R.shade(color, 0.6), true)
                    neo.draw.circle(bx + bw2 / 2, by + bh / 2, bw2 / 2 - 4, R.theme.scene_text, false)
                    neo.draw.text(look.label, bx, by + bh + 4, bw2, 20, 13, look.text_color or R.theme.scene_text, 0, false)
                end,
                act = st.phase == "play" and function()
                    R.part_state(p, "button:" .. id).lit_until = p.clock + 250
                    if def.steps[st.at] == id then
                        st.at = st.at + 1
                        if st.at > #def.steps then p.solve() end
                    elseif (st.forgiven or 0) < (def.tolerance or 0) then
                        -- (tolerance = n: so many wrong presses are let pass before it starts over.)
                        st.forgiven = (st.forgiven or 0) + 1
                    else
                        local how = def.on_wrong_press or "restart"
                        if how == "fail" then
                            p.wrong()
                            p.leave()
                        elseif how == "flash" then
                            p.wrong(nil, true)
                            R.parts_outcome(p, "flash")
                            sequence_again(p)
                        else
                            p.wrong()
                            sequence_again(p)
                        end
                    end
                end or nil }
            if type(b) == "table" then
                for _, f in ipairs({ "picture", "frame", "warp", "shape", "press", "release_ms", "sounds", "looks", "pressed_look", "layer" }) do
                    if b[f] ~= nil then t[f] = b[f] end
                end
            end
            out[#out + 1] = t
        end
        if st.phase == "play" and def.time_ms and not neo.relaxed() then
            out[#out + 1] = { id = "timebar", x = 60, y = a.h - 60, w = a.w - 120, h = 14,
                draw = function(look, on, bx, by, bw2, bh)
                    local share = math.max(0, 1 - st.clock / def.time_ms)
                    neo.draw.fill(bx, by, bw2, bh, R.theme.veil)
                    neo.draw.fill(bx, by, math.floor(bw2 * share), bh, look.color or (share > 0.25 and R.theme.success or R.theme.danger))
                end }
        end
        return out
    end,
    reset = function(p) sequence_again(p) end,
}

-- ── custom: the maker's own: enter(p), draw(p, neo.draw) (on the `parts` layer, under the parts), tick(p, ms);
-- p.solve(), p.leave(), p.wrong(); the pointer in p.pointer; and parts of its own (`parts`, `spots`, `decor`) ──
R.puzzle_kinds.custom = {
    under = function(p) if p.def.draw then R.run(p.def.draw, p, neo.draw) end end,
    tick = function(p, ms) if p.def.tick then R.run(p.def.tick, p, ms) end end,
}
