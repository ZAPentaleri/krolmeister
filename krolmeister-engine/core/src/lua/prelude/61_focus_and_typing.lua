-- Part of the Krolmeister Project (2019-2026).
-- ── the focus and typing ──────────────────────────────────────────────────
-- (Games 22 to 25 and 01R, as game 22's interface does: the things that can be focused are those beside the plain texts
-- and pictures, while shown and usable. Focus moved on from a panel goes through the panels' things in the order made,
-- from the one after the focused one, round through the panels after it in the order made and back to the first, to the
-- first that can be focused on a panel taking the keyboard; with nothing focused it starts at the first panel's first
-- thing. Sent to a panel that does not hold the focus it does nothing, and says no. Moved back (game 22's Shift+Tab and
-- its arrows, see `KrolBoot.focusKeys`), the same walk the other way, with nothing focused from the last panel's last
-- thing; with nothing focused and nothing found it says no.)
function KrolBoot.focusable(w)
    local kinds = { Button = true, CheckBox = true, RadioButton = true, Slider = true, EditBox = true, ListBox = true, ScrollBar = true }
    return kinds[w.kind] == true and not w.hidden and w.enabled ~= false
end
-- (Games 19 to 22 and the two Dossier games: one control of all the panels holds the focus. A press on a control other
-- than a plain text or picture focuses it (a press on a list box's own bar focuses the bar, which takes no keys:
-- `KrolBoot.focusOnBar`); a press that no control takes on the panel holding the focus, while that panel is shown and
-- usable, lets it go; a button let go, after a press on it, wherever it is let go, unless its panel takes the keyboard.
-- The focused control is the one typed into. Games 23, 24, 25 and 01R: one focus too, taken by a press on a button,
-- check box, radio button, slider, text box or scroll bar (a list box's own bar the bar), never by a list box's rows;
-- nothing lets it go but another taking it, the control hidden or made unusable, or the panel's show focusing its first
-- thing.)
function KrolBoot.focusOn(w, onBar)
    KrolBoot.focusPressed, KrolBoot.focusOnBar = w, onBar == true
    cheat.typingInto = w
end
function KrolBoot.focusOut()
    KrolBoot.focusPressed, KrolBoot.focusOnBar = nil, false
    cheat.typingInto = nil
end
-- (Games 23, 24, 25 and 01R: Tab, Shift+Tab and the "cycleFocus" action move the focus only within the panel holding
-- it, through its things in the order made from the one after the focused one (before it, going back), round to the
-- first (the last), to the first shown and usable, plain texts too; with the focus elsewhere or nowhere they do
-- nothing. True when the focus moved.)
function KrolBoot.cycleFocusInPanel(panel, back)
    local focus = KrolBoot.focusPressed
    if not focus or focus.panel ~= panel then return false end
    local ring, at = {}, nil
    for _, x in ipairs(panel.list) do
        if x.kind ~= "Bg" then
            ring[#ring + 1] = x
            if x == focus then at = #ring end
        end
    end
    if not at then return false end
    for n = 1, #ring - 1 do
        local x = ring[(at - 1 + (back and -n or n)) % #ring + 1]
        if not x.hidden and x.enabled ~= false then
            KrolBoot.focusOn(x)
            x.allChosen = nil
            return true
        end
    end
    return false
end
function KrolBoot.cycleFocus(panel, back)
    if krol.feature.focusCyclesInPanel then return KrolBoot.cycleFocusInPanel(panel, back) end
    local focus = cheat.typingInto
    if focus and focus.panel ~= panel then return false end
    local ring = {}
    for _, p in ipairs(panels) do
        for _, x in ipairs(p.list) do ring[#ring + 1] = x end
    end
    if #ring == 0 then return true end
    local start = back and #ring or 1
    for i, x in ipairs(ring) do
        if x == focus then start = back and i - 1 or i + 1 end
    end
    for n = 0, #ring - 1 do
        local x = ring[(start - 1 + (back and -n or n)) % #ring + 1]
        if x == focus then return true end
        if KrolBoot.focusable(x) and x.panel.config.enableKeyboard == true then
            KrolBoot.focusOn(x)
            x.allChosen = nil
            return true
        end
    end
    return focus ~= nil
end
-- The text box that typing goes to: the topmost one showing. (All ten interfaces of games 19 to 25, 01R and
-- the Dossier games: the focused thing, if a text box; with none, typing goes nowhere. No panel takes
-- the keyboard by a text box typed into: game 22's every-panel switch is the published framework's automation one,
-- never on, and the interface of 23, 24, 25 and 01R takes `enableKeyboard` but never uses it.)
local function typingBox()
    local chosen = cheat.typingInto
    if krol.feature.typingToFocusedOnly then
        if chosen and chosen.kind == "EditBox" and not chosen.hidden and chosen.enabled and chosen.panel.visible and chosen.panel.enabled then
            return chosen
        end
        return nil
    end
    if chosen and not chosen.hidden and chosen.enabled and chosen.panel.visible and chosen.panel.enabled then return chosen end
    local box = nil
    for i = #panels, 1, -1 do
        local p = panels[i]
        if p.visible and p.enabled then
            for j = #p.list, 1, -1 do
                local w = p.list[j]
                if w.kind == "EditBox" and not w.hidden and w.enabled then box = w break end
            end
        end
        if box then break end
    end
    return box
end

cheat.typingBox = typingBox

