-- Part of the Krolmeister Project (2019-2026).
-- ── a thing of the interface clicked ──────────────────────────────────────
-- The number a clicked button is told with, beside its name. (Games 19 to 25, 01R and the Dossier games: the button's
-- number in its panel, the panel's count of things added before it but the background, from 1, which no setting
-- changes. The other games: its value.)
function KrolBoot.buttonValue(w)
    if krol.feature.buttonNumberByPlace and w.madePlace then return w.madePlace end
    return tonumber(w.value) or 0
end

-- A thing of the interface clicked: a button is told so, one of a set of buttons is chosen, a checkbox turns over.
-- False if it is none of those, or does not take clicks now.
function KrolBoot.widgetPress(w, p)
    if w.hidden or not (w.enabled and p.enabled) then return false end
    if w.kind == "Button" then
        -- (The six interfaces of games 19 to 22 and the Dossier games: let go, a button lets the focus go first unless
        -- its panel takes the keyboard (game 22's `enableKeyboard`); see `KrolBoot.focusOn`.)
        if krol.feature.buttonReleasesFocus and not (krol.feature.keyboardPanelKeepsFocus and p.config.enableKeyboard == true) then KrolBoot.focusOut() end
        -- (Told "default" with its number and its name: games 22 to 25 and 01R's inventory hands both on to the game,
        -- the item's button named for the item.)
        tell(w, "default", KrolBoot.buttonValue(w), w.c and w.c.name)
        return true
    end
    if w.kind == "RadioButton" then
        -- One of a set: the others of its group in the panel are let go. It is told its place among them, counted from
        -- zero. (game 23's conversation passes that on as the reply chosen; the Dossier game's handlers take no value.
        -- The place is counted in the order the group's buttons were made.)
        local place, n = nil, 0
        for k = 1, #p.list do
            local other = p.list[k]
            if other.kind == "RadioButton" and other.c.groupName == w.c.groupName then
                other.value = other == w
                if other == w then place = n end
                n = n + 1
            end
        end
        tell(w, "default", place)
        return true
    end
    if w.kind == "CheckBox" then
        w.value = not (w.value and w.value ~= 0)
        -- (With the box's new value, 1 or 0.) (Games 22 to 25 and 01R, as game 22's interface does: the control's name
        -- is the event's text.)
        tell(w, w.value and "checkboxChecked" or "checkboxUnchecked", w.value and 1 or 0, krol.feature.checkboxTellsName and w.c and w.c.name or nil)
        -- (No plain "default" event follows: a checkbox has no default event (its kind's own event is none), in
        -- games 22 to 25 and 01R and in games 19, 20 and 21 and the two Dossier games.)
        return true
    end
    return false
end

-- (Games 22 to 25 and 01R, as game 22's interface does: a panel's control under the pointer is the first made that is
-- shown, enabled and a control proper (plain texts and pictures, the background among them, are never under it);
-- and a panel keeps a click or a press from the scene when such a control is under the pointer, or when the pointer
-- is in the panel's rectangle and the panel was not made with captureClicks false. In all six interfaces, the
-- pointer is offered first to the focused control of the panel, if shown and enabled: a control
-- pressed and still held takes everything (see `interfaceMouse`); the text box typed into takes it while the
-- pointer is on it. The first Dossier game's panels take the same control. Its lit mark over a panel, in its
-- interface, walks the list in order only: `inOrder`.)
KrolBoot.plainKinds = { Bg = true, Static = true, VarStatic = true }
function KrolBoot.panelTaker(p, x, y, inOrder)
    local f = not inOrder and cheat.typingInto or nil
    if f and f.panel == p and f.kind == "EditBox" and not f.hidden and f.enabled ~= false and inRect(widgetRect(f), x, y) then
        for j = 1, #p.list do
            if p.list[j] == f then return f, j end
        end
    end
    for j = 1, #p.list do
        local w = p.list[j]
        if not KrolBoot.plainKinds[w.kind] and not w.hidden and w.enabled ~= false then
            local o = widgetRect(w)
            local on = inRect(o, x, y)
            if not on and w.kind == "ListBox" and type(w.c.scrollBar) == "table" and isValue(w.c.scrollBar.onScreen) then
                on = inRect(widgetRect({ kind = "ScrollBar", c = w.c.scrollBar, panel = p }), x, y)
            end
            if on then return w, j end
        end
    end
    return nil
end
function KrolBoot.panelKeepsPointer(p, x, y)
    if KrolBoot.panelTaker(p, x, y) then return true end
    local area = p.bg and (p.bg.at or p.bg.c.onScreen)
    return p.config.captureClicks ~= false and inRect(area, x, y)
end

