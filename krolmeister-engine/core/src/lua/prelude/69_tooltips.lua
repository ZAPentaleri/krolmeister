-- Part of the Krolmeister Project (2019-2026).
-- ── tooltips ──────────────────────────────────────────────────────────────
-- A panel's tooltip, as games 19 to 22 and the Dossier games work it, each frame the panel is drawn: its control under
-- the pointer (the first made, shown and usable, a control proper, updated while the panel is usable) changing to
-- another sets the rest time to 0 and looks the control's `tooltipText` up: none or empty puts the tooltip out; else
-- the text the game's tables hold under that name becomes its text (a name they lack leaves the text as it was). The
-- same control adds the frame's seconds; none under the pointer, after one, hides it and empties its text. While a
-- control is under it, the game's flag (19 and D01 "PreventTooltips", the others "PreventTooltips_FL") set puts every
-- tooltip out; it shows while the rest time is above 1 second and below 10, it is not put out and the flag lets it.
-- Coming to show, a text of no size puts it out; otherwise it is placed once: its left one right of the pointer, its
-- bottom six above it, at least 5 from the screen's left and top and its far edges 7 inside the 800 by 600 screen. The
-- pointer over it puts it out. Drawn: a box from 4 left of its text and 1 above to 2 right and 2 below in 255/16/53/60,
-- the text on one line in the "UIFont" face in white, its color closing 1 - 0.7^(30 x the frame's seconds) of the way
-- from clear to white each frame it is drawn (the interface's text color starting at its hidden color), and a white
-- line round the box. The screen is the games' own answer, 800 by 600, and a name the tables lack is answered nothing
-- by every game's Engine_Autotext. Games 23, 24, 25 and 01R: the same numbers, face, flag, box and line, but: the
-- control under the pointer is looked at only as the pointer moves; one changing to another (or to none) starts the
-- rest from the clock's time then, and is looked up only while the pointer is within it, else (and for none) the
-- tooltip is hidden and its text emptied, its size kept; the rest is the clock's time since, whatever is under the
-- pointer; placed with its left 20 right of the pointer and its top 18 above it, at least 5 from the screen's left and
-- top and its far edges 7 inside it; its text drawn white at once (`tooltipOnMove`).
function KrolBoot.tooltipDraw(p, x, y)
    if not krol.feature.panelTooltips then return end
    local tip = p.tip
    if not tip then
        tip = { rest = 0, text = "", w = 0, h = 0, ink = 0 }
        p.tip = tip
    end
    if krol.feature.tooltipOnPointerMoves then return KrolBoot.tooltipOnMove(p, tip, x, y) end
    local over = tip.last
    if p.enabled then over = KrolBoot.panelTaker(p, x, y, true) end
    local f = fontNamed("UIFont") or {}
    local function setText(s)
        tip.text = s or ""
        tip.h, tip.w = 0, 0
        if tip.text ~= "" then
            local h, wide = krol.text_measure(tip.text, faceKind(f, false), KrolBoot.fontSize(f), 100000, false)
            tip.h, tip.w = math.floor((h or 0) + 0.5), math.floor((wide or 0) + 0.5)
        end
    end
    if not over and tip.last then
        tip.out, tip.shown = false, false
        setText("")
    end
    if over and over ~= tip.last then
        tip.rest = 0
        local name = over.c and over.c.tooltipText
        if name == nil or tostring(name) == "" then
            tip.out = true
        else
            tip.out = false
            if Autotext[tostring(name)] ~= nil then setText((words(tostring(name), true))) end
        end
    elseif over then
        tip.rest = tip.rest + (KrolBoot.frameSeconds or 0)
    end
    tip.last = over
    if not over then return end
    local flag = rawget(Flags, krol.feature.tooltipFlagPlainName and "PreventTooltips" or "PreventTooltips_FL")
    local off = flag == true or flag == 1
    if not (tip.rest > 1 and tip.rest < 10) or tip.out or off then
        tip.shown = false
        return
    end
    if not tip.shown then
        if tip.w == 0 or tip.h == 0 then
            tip.out = true
            return
        end
        tip.shown = true
        local tx, ty = math.max(5, x + 1), math.max(5, y - tip.h - 6)
        tip.x, tip.y = math.min(800 - tip.w - 7, tx), math.min(600 - tip.h - 7, ty)
    end
    local l, t, r, b = tip.x, tip.y, tip.x + tip.w, tip.y + tip.h
    if x >= l and x < r and y >= t and y < b then
        tip.out, tip.shown = true, false
        return
    end
    tip.ink = (tip.ink or 0) + (255 - (tip.ink or 0)) * (1 - 0.7 ^ (30 * (KrolBoot.frameSeconds or (1 / 30))))
    KrolBoot.tooltipBox(tip, f, math.floor(tip.ink + 0.5))
end
-- (The tooltip's box, its words in `ink` (all four parts of the color alike) and its line; see `KrolBoot.tooltipDraw`.)
-- (A box behind words and the line round it, shared by the tooltips and games 22 to 25 and 01R's text records given a
-- background (`draw.Text`): filled from 4 left of the words and 1 above to 2 right and 2 below, the line on the box's
-- edges.)
function KrolBoot.backBox(bl, bt, br, bb, c)
    krol.fill(bl, bt, br, bb, c.r or 0, c.g or 0, c.b or 0, c.a or 255)
end
function KrolBoot.backLine(bl, bt, br, bb, c)
    local r, g, b, a = c.r or 0, c.g or 0, c.b or 0, c.a or 255
    krol.fill(bl, bt, br + 1, bt + 1, r, g, b, a)
    krol.fill(bl, bb, br + 1, bb + 1, r, g, b, a)
    krol.fill(bl, bt + 1, bl + 1, bb, r, g, b, a)
    krol.fill(br, bt + 1, br + 1, bb, r, g, b, a)
end
function KrolBoot.tooltipBox(tip, f, ink)
    local l, t, r, b = tip.x, tip.y, tip.x + tip.w, tip.y + tip.h
    krol.clip()
    local bl, bt, br, bb = l - 4, t - 1, r + 2, b + 2
    KrolBoot.backBox(bl, bt, br, bb, { r = 16, g = 53, b = 60, a = 255 })
    textIn(tip.text, f, false, Color:New(ink, ink, ink, ink), Rect:New(l, t, r, b), { horzAlign = "left", vertAlign = "top", wrap = false }, 255)
    KrolBoot.backLine(bl, bt, br, bb, { r = 255, g = 255, b = 255, a = 255 })
end
function KrolBoot.tooltipOnMove(p, tip, x, y)
    local f = fontNamed("UIFont") or {}
    local now = os.clock()
    local function setText(s)
        tip.text = s or ""
        if tip.text ~= "" then
            local h, wide = krol.text_measure(tip.text, faceKind(f, false), KrolBoot.fontSize(f), 100000, false)
            tip.h, tip.w = math.floor((h or 0) + 0.5), math.floor((wide or 0) + 0.5)
        end
    end
    if p.enabled and (x ~= tip.px or y ~= tip.py) then
        tip.px, tip.py = x, y
        local over = KrolBoot.panelTaker(p, x, y, true)
        if over ~= tip.last then
            tip.since, tip.last = now, over
            local name = over and over.c and over.c.tooltipText
            if over and not over.hidden and inRect(widgetRect(over), x, y) and name ~= nil and tostring(name) ~= "" then
                tip.out = false
                if Autotext[tostring(name)] ~= nil then setText((words(tostring(name), true))) end
            elseif over and not over.hidden and inRect(widgetRect(over), x, y) then
                tip.out = true
            else
                tip.out, tip.shown, tip.text = false, false, ""
            end
        end
    end
    local flag = rawget(Flags, "PreventTooltips_FL")
    local off = flag == true or flag == 1
    local rest = now - (tip.since or now)
    if not (rest > 1 and rest < 10) or tip.out or off then
        tip.shown = false
        return
    end
    if not tip.shown then
        if tip.w == 0 or tip.h == 0 then
            tip.out = true
            return
        end
        tip.shown = true
        local tx, ty = math.max(5, x + 20), math.max(5, y - 18)
        tip.x, tip.y = math.min(800 - tip.w - 7, tx), math.min(600 - tip.h - 7, ty)
    end
    if x >= tip.x and x < tip.x + tip.w and y >= tip.y and y < tip.y + tip.h then
        tip.out, tip.shown = true, false
        return
    end
    if tip.text ~= "" then KrolBoot.tooltipBox(tip, f, 255) end
end

