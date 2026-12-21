-- Part of the Krolmeister Project (2019-2026).
-- ── the interface's frame ─────────────────────────────────────────────────
-- (Games 22 to 25, 01R and D01, in every one of their interfaces: each frame a button works out its state
-- (hidden if not shown, disabled if it cannot be used, pressed, under the pointer, else normal), and every color of
-- its two pictures goes part of the way toward that state's color, by 1 - r^(30 x the frame's seconds): r is 0.8
-- (0.3 while pressed) in games 22 and D01, 0.75 (0.25 while pressed) in games 23, 24, 25 and 01R. Each starts at
-- the hidden color. The second picture takes no colors from the script: white, but 200/128/128/128 when disabled
-- and clear when hidden. The first takes the script's, a missing one a fixed color (see below). Buttons of a panel
-- not shown are not worked, keeping their colors: a hidden dialog's drawing, where the fade is done,
-- returns at once.)
do
    local function blend(now, to, k)
        return Color:New(now.a + (to.a - now.a) * k, now.r + (to.r - now.r) * k, now.g + (to.g - now.g) * k, now.b + (to.b - now.b) * k)
    end
    local function plain(c) return { a = tonumber(c.a) or 255, r = tonumber(c.r) or 0, g = tonumber(c.g) or 0, b = tonumber(c.b) or 0 } end
    local clear, white, gray = { a = 0, r = 0, g = 0, b = 0 }, { a = 255, r = 255, g = 255, b = 255 }, { a = 200, r = 128, g = 128, b = 128 }
    -- (Games 19 to 22 and the two Dossier games: the other controls' pictures fade as a button's do, each picture's
    -- color closing 1 - r^(30 x the frame's seconds) of the way from where it stands (clear, the hidden color, at
    -- first) toward its state's color. A picture's colors are its part's `renderStates` (normal, disabled, mouseOver,
    -- pressed; only a Color counts); any other, and every state of a picture with no such table, is white, but
    -- 200/128/128/128 when disabled and clear when hidden; the focused state is white. `key` names the picture within
    -- `w`, `of` its part's table; the color to draw it in is given back.)
    function KrolBoot.partFade(w, key, of, state, r)
        local to = clear
        if state ~= "hidden" then
            local states = type(of) == "table" and type(of.renderStates) == "table" and of.renderStates or nil
            local t = nil
            if states then
                if state == "normal" then t = states.normal elseif state == "disabled" then t = states.disabled
                elseif state == "over" then t = states.mouseOver elseif state == "pressed" then t = states.pressed end
            end
            to = isValue(t) and plain(t) or (state == "disabled" and gray or white)
        end
        w.partFades = w.partFades or {}
        local now = w.partFades[key]
        now = blend(now and plain(now) or clear, to, 1 - r ^ (30 * (KrolBoot.frameSeconds or (1 / 30))))
        w.partFades[key] = now
        return now
    end
    -- (The six interfaces' check box (a radio button drawn the same way), slider and scroll bar, worked each frame
    -- their panel is drawn, shown or not: the state is hidden when not shown, disabled when it or its panel cannot be
    -- used; then a check box is pressed while held after a press on it and while chosen, else over under the pointer,
    -- else normal; a slider pressed while its grip is held, over, focused, normal; a scroll bar disabled too while
    -- there is nothing to scroll, then over (the pointer anywhere on it), focused, normal. r is 0.3 while pressed, else
    -- 0.8. A check box's box and its mark both take that state, but the mark is hidden while not chosen; a slider's
    -- track, fill and handle, and a scroll bar's track, arrows and handle, all take it. The list box and the text box
    -- fade only while shown: see `cheat.listDraw` and the text box's drawing.)
    function KrolBoot.controlFade(w, p, o, x, y, down)
        if not krol.feature.controlsFade or not o then return end
        local kind, c = w.kind, w.c
        local usable = w.enabled ~= false and p.enabled ~= false
        if kind == "CheckBox" or kind == "RadioButton" then
            local on = w.value ~= nil and w.value ~= false and w.value ~= 0
            local state = "normal"
            if w.hidden then state = "hidden" elseif not usable then state = "disabled"
            elseif (down and KrolBoot.boxPressed == w) or on then state = "pressed"
            elseif inRect(o, x, y) then state = "over" end
            local r = state == "pressed" and 0.3 or 0.8
            KrolBoot.partFade(w, "box", c, state, r)
            KrolBoot.partFade(w, "mark", nil, on and state or "hidden", r)
        elseif kind == "Slider" then
            local state = "normal"
            if w.hidden then state = "hidden" elseif not usable then state = "disabled"
            elseif dragging == w then state = "pressed" elseif inRect(o, x, y) then state = "over"
            elseif KrolBoot.focusPressed == w then state = "focus" end
            local r = state == "pressed" and 0.3 or 0.8
            KrolBoot.partFade(w, "track", c, state, r)
            KrolBoot.partFade(w, "fill", nil, state, r)
            KrolBoot.partFade(w, "handle", nil, state, r)
        elseif kind == "ScrollBar" then
            local parts = barParts(w)
            local state = "normal"
            if w.hidden then state = "hidden" elseif not usable or not parts or parts.idle then state = "disabled"
            elseif inRect(o, x, y) then state = "over"
            elseif KrolBoot.focusPressed == w then state = "focus" end
            KrolBoot.partFade(w, "track", c, state, 0.8)
            KrolBoot.partFade(w, "up", c.upArrow, state, 0.8)
            KrolBoot.partFade(w, "down", c.downArrow, state, 0.8)
            KrolBoot.partFade(w, "handle", c.handle, state, 0.8)
        end
    end
    -- (The six interfaces: a panel draws every control of its list each frame, shown or not, and a button,
    -- check box, radio button, slider or scroll bar hidden by its script draws itself in its hidden state, its
    -- pictures and words closing toward clear at r 0.8, until clear; a picture whose color is clear is skipped, and a
    -- color is put on the screen at a whole 255th, so below half of one nothing shows. The list box, the text box and
    -- the plain texts draw nothing while hidden. `KrolBoot.hiddenFading` keeps `w.hideFade`, the share of its words'
    -- color left (a control never shown has none), and says whether the hidden control still shows anything;
    -- `KrolBoot.hideTint` gives a words color so closed toward clear.)
    function KrolBoot.hiddenFading(w)
        if not krol.feature.hiddenControlsFadeOut then return false end
        local kind = w.kind
        if not (kind == "Button" or kind == "CheckBox" or kind == "RadioButton" or kind == "Slider" or kind == "ScrollBar") then return false end
        if not w.hidden then
            w.hideFade = 1
            return false
        end
        w.hideFade = (w.hideFade or 0) * 0.8 ^ (30 * (KrolBoot.frameSeconds or (1 / 30)))
        local function seen(t) return t ~= nil and (tonumber(t.a) or 0) >= 0.5 end
        local any = 255 * w.hideFade >= 0.5 or seen(w.fadeNow) or seen(w.fadeFgNow)
        for _, t in pairs(w.partFades or {}) do any = any or seen(t) end
        return any
    end
    function KrolBoot.hideTint(w, color)
        if not (w.hidden and krol.feature.hiddenControlsFadeOut) then return color end
        local t = isValue(color) and plain(color) or white
        local k = w.hideFade or 0
        return Color:New(t.a * k, t.r * k, t.g * k, t.b * k)
    end
    -- (A words color closing 1 - r^(30 x the frame's seconds) of the way from `now` (clear when none) toward `to`
    -- (white when not a Color): the list box's rows; see `cheat.listDraw`.)
    function KrolBoot.inkFade(now, to, r)
        return blend(now and plain(now) or clear, isValue(to) and plain(to) or white, 1 - r ^ (30 * (KrolBoot.frameSeconds or (1 / 30))))
    end
    function KrolBoot.buttonFade(w, p, o, x, y, down)
        -- (Games 19 to 25, 01R and both Dossier games, all as game 22 and the first Dossier game.)
        if not krol.feature.buttonsFade then return end
        local state = "normal"
        if w.hidden then state = "hidden"
        elseif not (w.enabled and p.enabled) then state = "disabled"
        elseif inRect(o, x, y) then state = down and "pressed" or "over" end
        local states = type(w.c.renderStates) == "table" and w.c.renderStates or nil
        -- (In all six interfaces: the first picture's states are normal, disabled, mouseOver and
        -- pressed; a state the script's table lacks is given a fixed color, written into that table, and hidden is
        -- always clear.)
        if states and not w.statesFilled then
            w.statesFilled = true
            if not isValue(states.normal) then states.normal = Color:New(255, 200, 200, 200) end
            if not isValue(states.disabled) then states.disabled = Color:New(200, 128, 128, 128) end
            if not isValue(states.mouseOver) then states.mouseOver = Color:New(255, 255, 255, 255) end
            if not isValue(states.pressed) then states.pressed = Color:New(255, 150, 150, 150) end
        end
        -- (Games 22 to 25 and 01R, in each one's interface: a flashing button goes between its mouse-over
        -- and its normal looks, each half until its color has come to the look's, one of its count used when the
        -- normal look is reached. Come means every part, rounded to the nearest whole (half up, held to 0..255),
        -- equals the look's.)
        if krol.feature.buttonFlashByLooks and (w.flashCount or 0) > 0 and (state == "normal" or state == "over") then
            state =w.flashLit and "over" or "normal"
        end
        local first = white
        local fixed = { normal = { a = 255, r = 200, g = 200, b = 200 }, disabled = gray, over = white, pressed = { a = 255, r = 150, g = 150, b = 150 } }
        if state == "hidden" then
            first = clear
        else
            local t = states and states[state == "over" and "mouseOver" or state]
            first = isValue(t) and plain(t) or fixed[state]
        end
        local second = state == "hidden" and clear or state == "disabled" and gray or white
        local quickerFade = krol.feature.buttonFadeQuicker
        local r =state == "pressed" and (quickerFade and 0.25 or 0.3) or (quickerFade and 0.75 or 0.8)
        local k = 1 - r ^ (30 * (KrolBoot.frameSeconds or (1 / 30)))
        w.fadeNow = blend(w.fadeNow and plain(w.fadeNow) or clear, first, k)
        w.fadeFgNow = blend(w.fadeFgNow and plain(w.fadeFgNow) or clear, second, k)
        if krol.feature.buttonFlashByLooks and (w.flashCount or 0) > 0 and (state == "normal" or state == "over") then
            local now = w.fadeNow
            local function whole(v)
                v = math.floor((tonumber(v) or 0) + 0.5)
                return v < 0 and 0 or v > 255 and 255 or v
            end
            if whole(now.a) == whole(first.a) and whole(now.r) == whole(first.r) and whole(now.g) == whole(first.g) and whole(now.b) == whole(first.b) then
                if w.flashLit then
                    w.flashLit = false
                else
                    w.flashCount = w.flashCount - 1
                    w.flashLit = true
                    if w.flashCount <= 0 then w.flashing = nil end
                end
            end
        end
    end
end

