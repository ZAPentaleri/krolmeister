-- Part of the Krolmeister Project (2019-2026).
-- ── the pointer over the interface ────────────────────────────────────────
-- Whether the pointer is on something of the interface as things stand now (a panel may have come up since
-- the frame began).
local function interfaceCovers(x, y)
    if krol.feature.pointerFirstMadeControl then
        for i = #panels, 1, -1 do
            local p = panels[i]
            if p.visible and not KrolBoot.modernHides(p) then
                local px, py = panelPoint(p, x, y)
                if KrolBoot.panelKeepsPointer(p, px, py) then return true end
            end
        end
        return false
    end
    for i = #panels, 1, -1 do
        local p = panels[i]
        if p.visible and not KrolBoot.modernHides(p) then
            local px, py = panelPoint(p, x, y)
            for j = #p.list, 1, -1 do
                local w = p.list[j]
                if not w.hidden and inRect(widgetRect(w), px, py) then return true end
            end
        end
    end
    return false
end

local function interfaceMouse(x, y, clicked, pressed, down)
    swallowed = false
    KrolBoot.uiTook = false
    if pressed then KrolBoot.boxPressed = nil end
    -- (Games 19 to 25, 01R and the Dossier games: whether this press is the window's double click, Windows' rule, for
    -- their interfaces' list boxes; see `KrolBoot.doubleClick` and `cheat.listMouse`.)
    if pressed then KrolBoot.pressDouble = krol.feature.listDoubleClick and KrolBoot.doubleClick("left", x, y) or false end
    -- (The six interfaces of games 19 to 22 and the Dossier games: a button pressed, as it is let go
    -- anywhere while it still holds the focus, shown and usable on a panel shown and usable, lets the focus go unless
    -- its panel takes the keyboard (game 22's `enableKeyboard`); let go over it, it is clicked besides.)
    if KrolBoot.buttonHeld and not down then
        local b = KrolBoot.buttonHeld
        KrolBoot.buttonHeld = nil
        if b == KrolBoot.focusPressed and not b.hidden and b.enabled ~= false and b.panel.visible and b.panel.enabled
           and not (krol.feature.keyboardPanelKeepsFocus and b.panel.config.enableKeyboard == true) then KrolBoot.focusOut() end
    end
    -- (A control holding the pointer takes its letting go too.)
    local editing = KrolBoot.edit and KrolBoot.edit.dragging
    if krol.feature.heldControlTakesInput and (barHeld or cheat.listHeld or dragging or editing) then KrolBoot.uiTook = true end
    if editing then
        -- (An edit box's choosing by drag: see `edit`.)
        swallowed = true
        local ex, ey = panelPoint(editing.panel, x, y)
        local o = widgetRect(editing)
        if o then KrolBoot.edit.drag(o, ex, down) else KrolBoot.edit.dragging = nil end
        return
    end
    if barHeld then
        swallowed = true
        barWork(x, y, down)
        return
    end
    if cheat.listHeld then
        swallowed = true
        cheat.listDrag(x, y, down)
        return
    end
    if dragging then
        swallowed = true
        if down then
            slide(dragging, x + (dragging.grip or 0))
        else
            tell(dragging, "sliderReleased", dragging.value)
            dragging = nil
        end
        return
    end
    local sx, sy = x, y
    for i = #panels, 1, -1 do
        local p = panels[i]
        if p.visible and not KrolBoot.modernHides(p) then
            local x, y = panelPoint(p, sx, sy)
            -- (The six interfaces of games 19 to 22 and the Dossier games: a press reaching a panel shown and usable
            -- focuses the control of it under the pointer; with none, it lets the focus go when this panel holds it.
            -- See `KrolBoot.focusOn`.)
            if pressed and krol.feature.pressFocusesControl and p.enabled then
                local taker = KrolBoot.panelTaker(p, x, y)
                if taker then KrolBoot.focusOn(taker, taker.kind == "ListBox" and not inRect(widgetRect(taker), x, y))
                elseif KrolBoot.focusPressed and KrolBoot.focusPressed.panel == p then KrolBoot.focusOut() end
                if taker and taker.kind == "Button" and inRect(widgetRect(taker), x, y) then KrolBoot.buttonHeld = taker end
            end
            -- (Games 23, 24, 25 and 01R: a press on a button, check box, radio button, slider,
            -- text box or scroll bar focuses it, one on a list box's own bar the bar, one on its rows nothing; a press
            -- elsewhere leaves the focus. See `KrolBoot.focusOn`.)
            if pressed and krol.feature.focusHeldTillTaken and p.enabled then
                local taker = KrolBoot.panelTaker(p, x, y)
                if taker and taker.kind == "ListBox" then
                    if not inRect(widgetRect(taker), x, y) then KrolBoot.focusOn(taker, true) end
                elseif taker and taker ~= KrolBoot.focusPressed then
                    KrolBoot.focusOn(taker)
                end
            end
            -- (Games 22 to 25 and 01R: the control that takes the pointer is the first made under it, and the panel
            -- keeps the click from the scene by its rectangle unless made with captureClicks false; see
            -- `KrolBoot.panelTaker`.)
            local from, to, by = #p.list, 1, -1
            if krol.feature.pointerFirstMadeControl then
                local taker, at = KrolBoot.panelTaker(p, x, y)
                if taker and (clicked or KrolBoot.releasedNow) then KrolBoot.uiTook = true end
                if not taker then
                    if KrolBoot.panelKeepsPointer(p, x, y) then
                        swallowed = true
                        return
                    end
                    from, to = 0, 1  -- (nothing of this panel: on to the next)
                else
                    from, to = at, at
                end
            elseif krol.feature.pointerFirstMadeThingsKeep then
                -- (The first Dossier game, in its interface: the same control takes the pointer, the
                -- focused one first, then the first made under it that is shown, enabled and a control proper; a
                -- scrolling panel's controls only while the pointer lies in the panel's own rectangle (its background's
                -- place), so its lines scrolled out of the box are never under the pointer. With none, a panel shown
                -- and usable keeps the click from the scene while the pointer lies in its rectangle, unless made with
                -- captureClicks false; otherwise the panels below are asked.)
                local area = p.bg and (p.bg.at or p.bg.c.onScreen)
                local inside = isValue(area) and inRect(area, x, y)
                local taker, at = KrolBoot.panelTaker(p, x, y)
                if taker and p.scrolls and not inside then taker = nil end
                if taker then
                    from, to = at, at
                elseif inside and p.enabled ~= false and p.config.captureClicks ~= false then
                    swallowed = true
                    return
                else
                    from, to = 0, 1
                end
            elseif krol.feature.panelWindowsTakePointer then
                -- (The second Dossier game, as its interface does: a panel is reached only by the pointer inside its
                -- own rectangle, so things of a scrolled panel lying outside it are never under the pointer; inside,
                -- its control under the pointer takes it, and with none the panel keeps the pointer from the scene
                -- unless made with captureClicks false.)
                local area = p.bg and (p.bg.at or p.bg.c.onScreen)
                if isValue(area) and not inRect(area, x, y) then
                    from, to = 0, 1
                else
                    local taker, at = KrolBoot.panelTaker(p, x, y)
                    if taker then
                        from, to = at, at
                    elseif isValue(area) and p.config.captureClicks ~= false then
                        swallowed = true
                        return
                    else
                        from, to = 0, 1
                    end
                end
            end
            for j = from, to, by do
                local w = p.list[j]
                if not w.hidden and w.kind == "ListBox" and cheat.listMouse(w, x, y, clicked, w.enabled and p.enabled, pressed) then
                    swallowed = true
                    return
                end
                if krol.feature.pointerFirstMadeControl and w.kind == "ListBox" then
                    swallowed = true
                    return
                end
                if not w.hidden and inRect(widgetRect(w), x, y) then
                    swallowed = true
                    local live = w.enabled and p.enabled
                    -- (A text box that is clicked is the one typed into from then on.)
                    if clicked and w.kind == "EditBox" and live then cheat.typingInto, w.allChosen = w, nil end
                    -- (The interface's edit box: a press puts its mark at the letter clicked; see `edit`.)
                    if pressed and w.kind == "EditBox" and live and KrolBoot.edit and krol.feature.editBoxPressPlacesMark then
                        cheat.typingInto, w.allChosen = w, nil
                        KrolBoot.edit.press(w, widgetRect(w), x)
                        return
                    end
                    if pressed and w.kind == "Slider" and live then
                        dragging = w
                        slide(w, x)
                        w.grip = KrolBoot.sliderGrip(w, x)
                        return
                    end
                    if w.kind == "ScrollBar" then
                        local parts = barParts(w)
                        if pressed and live and parts and not parts.idle then
                            local part = inRect(parts.up, x, y) and "up" or inRect(parts.down, x, y) and "down"
                                         or inRect(parts.handle, x, y) and "handle" or (y < parts.handle.top and "above" or "below")
                            barHeld = { w = w, part = part, frames = 0, grip = y - parts.handle.top }
                            barWork(x, y, true)
                        end
                        return
                    end
                    -- (Games 22 to 25 and 01R, as game 22's interface does: a checkbox or a button of a set turns over
                    -- only when let go over it after a press that began on it. Games 19, 20, 21 and the two Dossier
                    -- games the same, their checkbox's and radio button's pointer handling being game 22's.)
                    local box = krol.feature.boxTurnsOnRelease and (w.kind == "CheckBox" or w.kind == "RadioButton")
                    if box and pressed then KrolBoot.boxPressed = w end
                    if box and clicked and KrolBoot.boxPressed ~= w then return end
                    if clicked and live and KrolBoot.widgetPress(w, p) then return end
                    if krol.feature.pointerFirstMadeControl then return end
                end
            end
        end
    end
end

-- (Games 22 and D01, and 19, 20, 21 and D02 alike (see below): the wheel goes to the panels' controls, each panel's
-- focused one first (the control last pressed), then the one under the pointer, and the interface has it before the
-- scene's records: 19, 20 and D01 hand the window's message to the interface before their own handler, which never sees
-- one taken; 21, 22 and D02 offer it to every handler nearest first, the interface's lying in front of the scene's.
-- True when the interface took it.)
function KrolBoot.interfaceWheel(x, y, notches)
    -- (Games 23, 24, 25 and 01R: the game hands the wheel's whole notches each frame to the panels from the front,
    -- each in turn till one takes it. A panel shown and usable with the pointer in its rectangle offers it to its
    -- focused control (see `KrolBoot.focusOn`), then to the one under the pointer; a scroll bar with something to
    -- scroll takes it, its place moved by a pixel a notch, toward its start as the wheel turns away from the player,
    -- and told; a list box gives it to its own bar, its first row moved likewise; a slider and the rest take none. Not
    -- taken, a scrolling panel moves the bar it names back by scrollPixels a notch (`KrolBoot.barWheel`) and takes it;
    -- another panel passes it on. A list box's bar counts in rows, its range the number of rows, its page the rows the
    -- box shows, so a notch moves the first row by one.)
    if notches ~= 0 and krol.feature.wheelToFrontPanel then
        local function takes(w)
            if not w or w.hidden or w.enabled == false then return false end
            if w.kind == "ScrollBar" then
                local parts = barParts(w)
                if not parts or parts.idle then return false end
                barMove(w, parts.q, parts.at - notches)
                return true
            elseif w.kind == "ListBox" then
                return cheat.listWheel(w, notches)
            end
            return false
        end
        for i = #panels, 1, -1 do
            local p = panels[i]
            if p.visible and p.enabled ~= false and not KrolBoot.modernHides(p) then
                local px, py = panelPoint(p, x, y)
                local area = p.bg and (p.bg.at or p.bg.c.onScreen)
                local w = KrolBoot.panelTaker(p, px, py)
                if (area and inRect(area, px, py)) or (not area and w) then
                    local f = KrolBoot.focusPressed
                    if f and f.panel == p and takes(f) then return true end
                    if w and w ~= f and takes(w) then return true end
                    if p.scrolls then
                        KrolBoot.barWheel(p, notches)
                        return true
                    end
                end
            end
        end
        return false
    end
    -- (Games 19, 20 and 21 and the second Dossier game as games 22 and D01: 19 and 20 hand their window's messages to
    -- the interface as the first Dossier game does, 21 and D02 their pointer's notches to each panel in turn as game 22
    -- does, and every interface's panel gives them to its controls and its scrolling alike.) (Each panel in turn from
    -- the front, while shown and usable, wherever the pointer is, offers the notches first to its focused control (the
    -- control last pressed), then to the first control under the pointer; a slider takes them (a step a notch), and a
    -- list box (its bar moved by the player's wheel lines a notch, read at each turn: `krol.wheel_lines`, the Windows
    -- client giving the system's setting, Android and the browser 3), each while shown and usable, the rest none; then
    -- the panel's own scrolling; a panel taking none passes them on to the next. Those of no panel go to the scene's
    -- records after.)
    if notches == 0 or not krol.feature.wheelToEveryPanel then return false end
    local function takes(w)
        if not w or w.hidden or w.enabled == false then return false end
        if w.kind == "Slider" then
            KrolBoot.sliderWheel(w, notches)
            return true
        elseif w.kind == "ListBox" then
            cheat.listWheel(w, notches * krol.wheel_lines(), true)
            return true
        end
        return false
    end
    for i = #panels, 1, -1 do
        local p = panels[i]
        if p.visible and p.enabled ~= false and not KrolBoot.modernHides(p) then
            -- (A list box's own bar holding the focus takes no wheel: see `KrolBoot.focusOn`.)
            local f = not KrolBoot.focusOnBar and KrolBoot.focusPressed or nil
            if f and f.panel == p and takes(f) then return true end
            local px, py = panelPoint(p, x, y)
            local w = KrolBoot.panelTaker(p, px, py, true)
            if w and w ~= f and takes(w) then return true end
            -- (Not taken by a control, it goes to the panel's own scrolling: a scrolling panel moves the bar it names
            -- (`KrolBoot.barWheel`). The bar itself takes no wheel. The panel's scrolling takes it only while the
            -- pointer, at its last move, lay within the panel's background, the panel shown and usable.)
            local area = p.bg and (p.bg.at or p.bg.c.onScreen)
            if p.scrolls and inRect(area, px, py) then
                KrolBoot.barWheel(p, notches)
                return true
            end
        end
    end
    return false
end

