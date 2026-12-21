-- Part of the Krolmeister Project (2019-2026).
-- ── keys to the interface ─────────────────────────────────────────────────
-- (Games 19 to 22 and the Dossier games: a key going down or up goes first to the focused control, while it is shown
-- and usable on a panel shown and usable. A check box or a radio button takes Space: down it is held, up after that it
-- is let go as a click lets it go; a slider takes its keys going down (`KrolBoot.sliderKey`), a list box its own
-- (`cheat.listKey`, not while its bar holds the focus); a text box keeps Up and Down and its mark's keys, typing being
-- its own (see `KrolBoot.editKeys`); a button and a scroll bar take none. Then, a key going down not taken: on a panel
-- that takes the keyboard (game 22's `enableKeyboard`), shown and usable, from the front, Tab moves the focus on (back
-- with Shift), and with something focused the arrows move it, Left and Up back, Right and Down on
-- (`KrolBoot.cycleFocus`); the first panel that says yes takes it. A key taken is kept from the scene's records: in
-- games 21, 22 and D02 going down and up, as they ask the interface first; in games 19, 20 and D01 only going
-- up, as they never keep a key going down from themselves. The list given, less what is kept.) (Games 23, 24,
-- 25 and 01R: a key going down is told to the handlers twice, the first time only when fresh (not a held key's repeat):
-- each time the focused control, usable on its panel shown and usable, is given it; if the fresh telling took it, the
-- second is answered yes at once; else at the second Tab (Shift+Tab back) moves the focus within the focus's panel
-- (`KrolBoot.cycleFocusInPanel`) and is taken, and any other key is given to the focused control again. A slider and a
-- scroll bar work their keys and take none (so a fresh press works a slider twice, a repeat once); a list box takes its
-- own (`cheat.listKey`), its bar focused working the bar's; a text box takes every key but Esc and Tab; the others
-- none. No control takes a key coming up. A key taken reaches no scene record but still meets the game's own keys
-- (`KrolBoot.cheatKeysFirst`). Gives the list as it came, the taken ones marked in `KrolBoot.keysTaken`.)
function KrolBoot.scrollBarKey(code, at, most, page)
    local to = nil
    if code == 33 then to = at - page elseif code == 34 then to = at + page
    elseif code == 36 then to = 0 elseif code == 35 then to = most
    elseif code == 37 or code == 40 then to = at - 1 elseif code == 38 or code == 39 then to = at + 1 end
    return to and math.max(0, math.min(most, to)) or nil
end
function KrolBoot.focusKeysMarked(list)
    local held, taken = KrolBoot.focusKeysHeld or {}, {}
    KrolBoot.focusKeysHeld, KrolBoot.keysTaken = held, taken
    local function give(code)
        local f = KrolBoot.focusPressed
        if not (f and f.enabled ~= false and not f.hidden and f.panel and f.panel.visible and f.panel.enabled) then return false end
        if f.kind == "Slider" then
            return KrolBoot.sliderKey(f, code)
        elseif f.kind == "ListBox" and KrolBoot.focusOnBar then
            -- (The list's own bar moves its rows. Its tellings go to its panel as the panel's own events,
            -- which no script hears: nothing is told.)
            local shown = cheat.listShowing(f)
            local to = KrolBoot.scrollBarKey(code, f.first or 0, math.max(0, #f.rows - shown), shown)
            if to then f.first = to end
            return false
        elseif f.kind == "ListBox" then
            return cheat.listKey(f, code)
        elseif f.kind == "ScrollBar" then
            local parts = barParts(f)
            if parts and not parts.idle and parts.at then
                local to = KrolBoot.scrollBarKey(code, parts.at, parts.far - parts.page, parts.page)
                if to then
                    barMove(f, parts.q, to)
                    tell(f, "sliderReleased", to)
                end
            end
            return false
        elseif f.kind == "EditBox" then
            return code ~= 27 and code ~= 9
        end
        return false
    end
    for i = 1, #list do
        local code, down = math.abs(list[i]), list[i] > 0
        if down then
            local fresh = not held[code]
            held[code] = true
            local took = fresh and give(code)
            if not took then
                local f = KrolBoot.focusPressed
                if code == 9 and f and f.panel and f.panel.visible and f.panel.enabled then
                    KrolBoot.cycleFocusInPanel(f.panel, KrolBoot.edit and KrolBoot.edit.shift)
                    took = true
                else
                    took = give(code)
                end
            end
            taken[i] = took or nil
        else
            held[code] = nil
        end
    end
    return list
end
function KrolBoot.focusKeys(list)
    if krol.feature.focusKeysTwice then return KrolBoot.focusKeysMarked(list) end
    if not krol.feature.focusedControlTakesKeys then return list end
    local kept = {}
    for i = 1, #list do
        local code, down = math.abs(list[i]), list[i] > 0
        local f, taken = KrolBoot.focusPressed, false
        if f and not f.hidden and f.enabled ~= false and f.panel and f.panel.visible and f.panel.enabled then
            if (f.kind == "CheckBox" or f.kind == "RadioButton") and code == 32 then
                taken = true
                if down then f.spaceHeld = true
                elseif f.spaceHeld then
                    f.spaceHeld = nil
                    KrolBoot.widgetPress(f, f.panel)
                end
            elseif f.kind == "Slider" and down then
                taken = KrolBoot.sliderKey(f, code)
            elseif f.kind == "ListBox" and down and not KrolBoot.focusOnBar then
                taken = cheat.listKey(f, code)
            elseif f.kind == "EditBox" and down then
                taken = code == 35 or code == 36 or code == 37 or code == 38 or code == 39 or code == 40 or code == 46
            end
        end
        if not taken and down and krol.feature.tabArrowsCycleFocus and (code == 9 or (code >= 37 and code <= 40 and KrolBoot.focusPressed)) then
            local back = code == 37 or code == 38 or (code == 9 and KrolBoot.edit and KrolBoot.edit.shift)
            for k = #panels, 1, -1 do
                local p = panels[k]
                if p.visible and p.enabled and p.config.enableKeyboard == true and KrolBoot.cycleFocus(p, back) then
                    taken = true
                    break
                end
            end
        end
        if not taken or (down and not krol.keyState.repeatPath) then kept[#kept + 1] = list[i] end
    end
    return kept
end
local function interfaceKeys(typed)
    if typed == "" then return end
    local box = typingBox()
    if not box then return end
    for k = 1, #typed do
        local ch = string.sub(typed, k, k)
        local text = tostring(box.text or "")
        if ch ~= "\n" and krol.feature.interfaceEditBox then
            -- (The interface's edit box: see `edit`.)
            text = KrolBoot.edit.typeChar(box, ch)
            box.allChosen = nil
            tell(box, "default", nil, text)
        elseif ch == "\n" then
            tell(box, "editboxString", nil, text)
            -- (The box's script may move typing on to another box, "cycleFocus": what follows goes there.)
            box = typingBox() or box
        else
            if box.allChosen then text = "" end
            if ch == "\b" then
                if not box.allChosen then text = string.sub(text, 1, -2) end
            else
                text = text .. ch
            end
            box.text, box.allChosen = text, nil
            box.auto = false
            -- (The box's own script may then trim the text and set it again.)
            tell(box, "default", nil, text)
        end
    end
end

