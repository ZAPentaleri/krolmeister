-- Part of the Krolmeister Project (2019-2026).
-- ── the platform's controls and menu ──────────────────────────────────────
-- Something done with the platform's controls. what: 0 a bar button (0 opens the platform's menu; the inventory's
-- presses the game's own, or puts back what is in hand where there is none), 1 an item chosen from the platform's
-- inventory (-1: what is in hand put back), 2 a reply picked (counted from zero).
function krol_modern_act(what, n)
    if what == 0 then
        if n == 0 then
            -- (Only while the game's own way into its menu would take a click.)
            if KrolBoot.menuOpenable() then KrolBoot.modernMenu = true end
        elseif n == 1 then
            -- (The game's own button for the inventory, as a click on it, where its strips have one shown: it opens
            -- or closes the inventory's pop-up and leaves what is in hand in hand, as the game's own does; a choice
            -- in the pop-up puts it back. Without one, what is in hand is put back.)
            for _, e in ipairs(KrolBoot.uiElements()) do
                if e.role == "inventory" and e.kind == "button" and e.action == n and e.shown and e.enabled and e.press then
                    KrolBoot.widgetPress(e.press.w, e.press.p)
                    return
                end
            end
            KrolBoot.putDown()
        elseif n == 30 then
            -- (The game's own button for its money, as a click on it.)
            local w = type(krol.money) == "table" and widgets[string.lower(krol.money.button or "")]
            if w then KrolBoot.widgetPress(w, w.panel) end
        else
            -- (Any other element the facts report, by its action: a button of the game's strips, or one of games 26 to
            -- 32's records, each pressed as a click on it.)
            for _, e in ipairs(KrolBoot.uiElements()) do
                if e.action == n and e.kind == "button" and e.shown and e.enabled then
                    if e.press then KrolBoot.widgetPress(e.press.w, e.press.p)
                    elseif e.pressNow then e.pressNow() end
                    return
                end
            end
            krol.fallback("lua.modern.action_unmatched", tostring(n))
        end
    elseif what == 1 then
        local name = n >= 0 and itemNames[n + 1]
        if not name then
            KrolBoot.putDown()
            return
        end
        -- (As a click on the item's own button of the game's inventory, which tells the game which was chosen.)
        if itemsIn then
            for _, w in ipairs(itemsIn.list) do
                if w.item and string.lower(w.item) == name then
                    tell(w, "default", KrolBoot.buttonValue(w), w.c and w.c.name)
                    return
                end
            end
        end
        KrolBoot.itemChosen("setText", nil, name)
    elseif what == 2 then
        local list, p = replies()
        if list[n + 1] then KrolBoot.widgetPress(list[n + 1], p) end
    end
end

-- One of the things the platform's menu offers: "continue", "new", "load" or "save" a game by name, "exit".
function krol_modern_menu(what, name)
    -- (A new game, a load or a save only while the platform's menu is up.)
    if (what == "new" or what == "load" or what == "save") and not KrolBoot.modernMenu then return end
    if what == "continue" then
        KrolBoot.modernMenu = false
    elseif what == "new" then
        KrolBoot.modernMenu = false
        KrolBoot.newGame()
    elseif what == "load" then
        KrolBoot.modernMenu = false
        KrolBoot.loadNamed(tostring(name or ""))
    elseif what == "save" then
        KrolBoot.saveNamed(name)
    elseif what == "exit" then
        krol.quit()
    end
end

-- An item's picture as its button in the game's inventory shows it (see `Player:AddInventoryItem`): the picture's
-- name, as the interface looks for it and as the game's own, and the item's part of it.
function krol_modern_item(n)
    local name = itemSpelled[n + 1]
    local item = name and Inventory[name]
    if type(itemPicture) ~= "string" or itemPicture == "" or type(item) ~= "table" or not isValue(item.srcRect) then return nil end
    local src = item.srcRect
    return "pui_default:" .. itemPicture, itemPicture, src.left, src.top, src.right, src.bottom
end

-- For each frame: whether the scene's part alone is to be shown, and that part.
function krol_modern_frame()
    if not KrolBoot.modern then return false end
    local l, t, r, b = viewRect()
    return screenNow() == "game", round(l), round(t), round(r), round(b)
end
end

