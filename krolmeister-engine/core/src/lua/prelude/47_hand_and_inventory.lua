-- Part of the Krolmeister Project (2019-2026).
-- ── the item in hand and the inventory ────────────────────────────────────
-- (Games 22 to 25 and 01R, as the original keeps the hand: an ordinary item in hand is out of the inventory panel
-- though the player still has it; `KrolBoot.heldName` names it. Games 19, 20 and 21 and the Dossier games the same,
-- their item adding taking the same second thing.)
function Player:AddInventoryItem(item, ...)
    if krol.feature.handKeptOutOfInventory and type(item) == "table" then
        -- (The item in hand added again is put down first; given with a true second thing it goes into the hand.)
        if KrolBoot.heldName == item.name then
            KrolBoot.heldName, heldItem = nil, nil
            held[item.name] = nil
        end
        if (...) == true then
            if held[item.name] then KrolBoot.panelRemoveItem(item.name) end
            held[item.name] = true
            KrolBoot.itemGiven(item.name)
            if KrolBoot.heldName and KrolBoot.heldName ~= item.name then
                local back = Inventory[KrolBoot.heldName]
                KrolBoot.heldName, heldItem = nil, nil
                if type(back) == "table" then held[back.name] = nil; Player:AddInventoryItem(back) end
            end
            KrolBoot.heldName, heldItem = item.name, Cursor[item.name]
            return
        end
    end
    if type(item) ~= "table" then krol.fallback("lua.inventory.add_bad_item", type(item)) end
    if type(item) ~= "table" or held[item.name] then return end
    held[item.name] = true
    KrolBoot.itemGiven(item.name)
    KrolBoot.panelAddItem(item, ...)
end
function KrolBoot.panelAddItem(item, ...)
    -- Each panel that makes things on request is asked in turn; the one whose script makes a button has it.
    -- (Games 20 to 25, 01R and the second Dossier game, as the original does: the inventory's own panel, the one whose background is
    -- "InvDialog", is the one asked, as the original names it. Game 25's journal panel, made before it, makes a line
    -- for any name it is given, and would take the items.)
    if itemsIn == nil and krol.feature.itemsToInvDialogPanel then
        for i = 1, #panels do
            local p = panels[i]
            if p.scrolls and p.bg and string.lower(tostring(p.bg.c.name)) == "invdialog" then itemsIn = p end
        end
    end
    -- (Games 19 to 25, 01R and the two Dossier games: the button is asked of the inventory's panel with an empty third
    -- string and a yes or no that the interface takes as for `UI:CreateObject`: a yes puts the button first in the
    -- panel's laying out, and nothing scrolls. Game 19 always says yes, the first Dossier game never; the others say
    -- what the inventory's script set as `InventoryInit.addToFront` (yes unless set otherwise, as game 22
    -- starts it), but no while the engine remakes a player's buttons at a load or a switch (games 19 and 20 keep it
    -- then: see `KrolBoot.remakeItems`).)
    local read = krol.feature.itemButtonAskedAhead
    local ahead = false
    if krol.feature.itemButtonAlwaysAhead then ahead = true
    elseif read and not krol.feature.itemButtonNeverAhead then ahead = InventoryInit.addToFront ~= false end
    if KrolBoot.itemsRemade then ahead = false end
    for i = 1, #panels do
        local p = panels[i]
        local maker = krol.feature.panelMakerSetAfterWins and (rawget(p, "createObject") or p.config.createObject) or p.config.createObject
        if p.scrolls and type(maker) == "function" and (itemsIn == nil or itemsIn == p) then
            local before = #p.list
            -- (The button is named for the item in capitals: the scripts send it messages so.)
            local ok, why
            if read then ok, why = pcall(maker, string.upper(item.name), "InvButton", "")
            else ok, why = pcall(maker, string.upper(item.name), "InvButton", ...) end
            if not ok then note("an item's button could not be made: " .. tostring(why)) end
            if #p.list > before then
                itemsIn = p
                for j = before + 1, #p.list do
                    p.list[j].made = true
                    p.list[j].item = item.name
                    p.list[j].foreground = { ovl = itemPicture, source = item.srcRect }
                end
                p.lastMade = p.list[#p.list]
                if read and ahead and ok and why then
                    KrolBoot.layAheadCount = (KrolBoot.layAheadCount or 0) + 1
                    p.lastMade.layAhead = KrolBoot.layAheadCount
                end
                break
            end
        end
    end
    layItems()
end
function Player:RemoveInventoryItem(item)
    if krol.feature.handKeptOutOfInventory and type(item) == "table" then
        -- (Games 22 to 25 and 01R, as the original does: the hand is emptied of the item whether or not it was in the
        -- inventory, and a stream showing the item looked at is ended. Games 19, 20 and 21 and the Dossier games the
        -- same: their item taking is games 22 to 25 and 01R's.)
        if KrolBoot.heldName == item.name then KrolBoot.heldName, heldItem = nil, nil end
        if Player.curViewableStream == "INVSTR_" .. item.name then
            Scene:EndStream("INVSTR_" .. item.name)
            Player.curViewableStream = ""
        end
        if not held[item.name] then return end
        held[item.name] = nil
        KrolBoot.itemTaken(item.name)
        KrolBoot.panelRemoveItem(item.name)
        return
    end
    if type(item) ~= "table" or not held[item.name] then return end
    held[item.name] = nil
    KrolBoot.itemTaken(item.name)
    -- (Games 20 to 25, 01R and the second Dossier game: an item taken out of the inventory leaves the hand too. The original checks that an item
    -- in hand is in the inventory ("on the cursor but that inventory item doesn't exist"); the prize counter's drawer
    -- counts on it, closing on the next click once the balls are put in.)
    if krol.feature.handLeavesWithItem and Cursor.currentInv ~= nil and Cursor.currentInv == Cursor[item.name] then Cursor.currentInv = nil end
    local p = itemsIn
    if not p then return end
    for i = #p.list, 1, -1 do
        if p.list[i].item == item.name then
            widgets[string.lower(item.name)] = nil
            table.remove(p.list, i)
        end
    end
    layItems()
end
-- (Games 22 to 25 and 01R: the item in hand put back into the inventory, as the original does: taken away, then given
-- again.)
function KrolBoot.putBackHeld()
    local item = KrolBoot.heldName and Inventory[KrolBoot.heldName]
    KrolBoot.heldName, heldItem = nil, nil
    if type(item) == "table" then
        held[item.name] = nil
        Player:AddInventoryItem(item)
    end
end
-- (The platform's own put-down of the item in hand: games 22 to 25 and 01R's hand put back, else the hand emptied.)
function KrolBoot.putDown()
    if krol.feature.handKeptOutOfInventory then KrolBoot.putBackHeld() else Cursor.currentInv = nil end
end
-- (Games 22 to 25 and 01R, as the original does: with an item in hand, choosing any item puts the one in hand back and
-- takes nothing; otherwise an ordinary item is taken out of the inventory into the hand. The item is found by the name
-- the message gives, without regard to capitals: an item's button, named for it in capitals, sends that name.)
function KrolBoot.chooseItem(which)
    local item = Inventory[which]
    if KrolBoot.heldName then
        KrolBoot.putBackHeld()
    elseif type(item) == "table" and held[item.name] then
        KrolBoot.panelRemoveItem(item.name)
        KrolBoot.heldName, heldItem = item.name, Cursor[item.name]
    end
    return true
end
-- (Games 22 to 25 and 01R: the inventory's other messages, as the original takes them: setValue puts the item in hand
-- back; show, hide and toggleHidden give, take or turn the item named.)
function KrolBoot.inventoryMessage(verb, a, b)
    if verb == "setValue" then
        if KrolBoot.heldName then KrolBoot.putBackHeld() end
        return
    end
    if verb ~= "toggleHidden" and verb ~= "show" and verb ~= "hide" then return end
    local item = Inventory[(type(b) == "string" and b ~= "") and b or a]
    if type(item) ~= "table" then return end
    local has = held[item.name] or KrolBoot.heldName == item.name
    if verb == "show" or (verb == "toggleHidden" and not has) then Player:AddInventoryItem(item)
    elseif has then Player:RemoveInventoryItem(item) end
end
-- (An item's button taken off the inventory panel.)
function KrolBoot.panelRemoveItem(name)
    local p = itemsIn
    if not p then return end
    for i = #p.list, 1, -1 do
        if p.list[i].item == name then
            widgets[string.lower(name)] = nil
            table.remove(p.list, i)
        end
    end
    layItems()
end
function Player:HasInventoryItem(item) return type(item) == "table" and held[item.name] == true end
-- Games 22 to 25, 01R and D02: the player's items in the order they were given (one in hand keeps its place), for
-- the count of them and an item's place among them.
KrolBoot.itemOrder = {}
function KrolBoot.itemGiven(name)
    for i = 1, #KrolBoot.itemOrder do
        if KrolBoot.itemOrder[i] == name then return end
    end
    KrolBoot.itemOrder[#KrolBoot.itemOrder + 1] = name
end
function KrolBoot.itemTaken(name)
    for i = #KrolBoot.itemOrder, 1, -1 do
        if KrolBoot.itemOrder[i] == name then table.remove(KrolBoot.itemOrder, i) end
    end
end
function KrolBoot.itemsInOrder()
    local list, listed = {}, {}
    for i = 1, #KrolBoot.itemOrder do
        local name = KrolBoot.itemOrder[i]
        if held[name] and not listed[name] then list[#list + 1], listed[name] = name, true end
    end
    for name in pairs(held) do
        if not listed[name] then list[#list + 1], listed[name] = name, true end
    end
    return list
end
-- How many items the player has.
function Player:GetInventorySize() return #KrolBoot.itemsInOrder() end
-- An item's place among the player's items, counted from 1; 0 for an item the player does not have. The second
-- Dossier game's action bar places a chosen action's picture by it.
function Player:GetInventoryIndex(item)
    local name = type(item) == "table" and item.name or item
    local list = KrolBoot.itemsInOrder()
    for i = 1, #list do
        if list[i] == name then return i end
    end
    return 0
end
-- Games 20 and D02: removes every inventory item the player carries.
function Player:ClearInventory()
    for name in pairs(held) do
        local item = Inventory[name]
        if item then Player:RemoveInventoryItem(item) end
    end
end
-- Game 21: registers a phone contact so the phone manager tracks it.
function Player:AddCellPhoneNumber(name) Message:Send("setText", "PhoneManager", 0, name, false) end
-- (Game 21: a text message is the number of its entry in the phone's data, an integer (the Lua library's argument error
-- otherwise), with a text after it when given (none otherwise), sent to the phone manager as "setValue" with that
-- number and text, the text not looked up. The phone manager's script adds the message to the phone's list, marks it
-- new, rings and has the phone open on its messages.)
if krol.feature.cellPhoneTexts then
    function Player:SendCellPhoneText(number, text)
        local n = tonumber(number)
        if n == nil then
            error(string.format("bad argument #1 to 'SendCellPhoneText' (number expected, got %s)", number == nil and "no value" or type(number)), 2)
        end
        Message:Send("setValue", "PhoneManager", krol.whole.nearest(n), text ~= nil and tostring(text) or "", false)
    end
end

