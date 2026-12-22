-- Part of the Krolmeister Project (2019-2026).
-- ── the item in hand and the pointer's shapes ─────────────────────────────
-- (The item in hand, games 22 to 25 and 01R: `Cursor.currentInv`, nothing until an item is taken up from the inventory;
-- a script puts it down by setting it to nil. The scripts compare it with `Cursor.INV_<item>`.)
local heldItem = nil
-- (An item of the inventory chosen: the inventory's button tells the engine "setText" with the item's name. It is
-- taken up; with an item in hand, any item chosen puts the one in hand back and takes nothing.)
function KrolBoot.itemChosen(verb, a, b)
    if verb == "setText" then
        local which = (type(b) == "string" and b ~= "") and b or ((type(a) == "string" and a ~= "") and a or nil)
        if which then
            -- (An item that is looked at, `isViewable` in the game's list of items, opens its `popUpScene` in a stream
            -- of its own, "INVSTR_" and the item's name, which ends only when a script ends it and holds the scene
            -- beneath while open; it is not taken in hand. `Player.curViewableStream` names that stream, and a
            -- script's `CloseInventory(true)` ends it so. The item is out of the inventory while it is looked at
            -- and is given back when its stream ends; one looked at before is given back first. All as in the
            -- original.)
            local item = krol.feature.itemViewablePopUp and Inventory[which] or nil
            if type(item) == "table" and item.isViewable and item.popUpScene then
                local before = Player.curViewableStream
                if before ~= "" then
                    local old = Inventory[string.sub(before, 8)]
                    Player:RemoveInventoryItem(old)
                    Player:AddInventoryItem(old)
                end
                local stream = "INVSTR_" .. item.name
                Player:RemoveInventoryItem(item)
                Scene:BeginStream({ stream = stream, scene = item.popUpScene, ends = "manual", captureInput = true })
                Player.curViewableStream = stream
                return true
            end
            local item = Cursor[which]
            -- (Games 19, 20 and 21 and the Dossier games: games 22 to 25 and 01R's hand, an ordinary item taken out of
            -- the inventory's list while it is held and put back after.)
            if krol.feature.handIsItem then return KrolBoot.chooseItem(which) end
            if heldItem ~= nil then heldItem = nil else heldItem = item end
        end
    elseif krol.feature.inventoryMessageBranches then
        -- (Games 19 and D01 too: their "Engine_Inv" taker has games 22 to 25 and 01R's five branches, by the message's
        -- kind: show, hide, toggleHidden, setText and setValue.)
        KrolBoot.inventoryMessage(verb, a, b)
    end
    return true
end
-- A press of a pointer button that Windows would make a double click, for the games that take the window's double-click
-- message (games 19 to 32 and the Dossier games, their window classes taking double clicks): the second press of the
-- same button within the double-click time of the first, inside the double-click box round the first (from half its
-- width and height before the first press, cut toward zero, its far edges out), as Windows makes the window's
-- double-click message; a double click starts no new pair. The time and box are the player's own system settings where
-- the platform has them (the Windows client reads Windows' double-click time and box at each press), otherwise Windows'
-- settings as shipped, 500 ms and 4 by 4 (`krol.double_click`); the box is taken in the game's pixels, the originals'
-- screen. `button` names the button; true when this press is a double click.
function KrolBoot.doubleClick(button, x, y)
    local now, last = os.clock() * 1000, KrolBoot.lastPress
    local ms, wide, tall = krol.double_click()
    local hw, hh = math.floor(wide / 2), math.floor(tall / 2)
    local again = last ~= nil and last.button == button and now - last.at < ms
                  and x >= last.x - hw and x < last.x + hw and y >= last.y - hh and y < last.y + hh
    KrolBoot.lastPress = (not again) and { button = button, at = now, x = x, y = y } or nil
    return again
end
do
    local mt = getmetatable(Cursor)
    local index = mt.__index
    -- (Games 26 to 32 (the pointer hub of game 26; the field names alike in 27 to 32): the scripts' `Cursor.leftDouble`
    -- and `Cursor.rightDouble` are true only while the hub tells a press of that button that came as the window's
    -- double-click message, false otherwise; see `ui.pointerTick`, framework/26_mouse_hub.lua.)
    local doubleFields = krol.feature.cursorDoubleFields
    mt.__index = function(t, k)
        if k == "currentInv" then return heldItem end
        if doubleFields and k == "leftDouble" then return KrolBoot.leftDouble == true end
        if doubleFields and k == "rightDouble" then return KrolBoot.rightDouble == true end
        return index(t, k)
    end
    -- (Games 19 and D01: the scripts' Cursor is a value of the game's own type whose metatable has only its field
    -- reader, so setting any field of it is Lua's own error for indexing such a value; its words are raised here by Lua
    -- itself, on a value of the same kind.)
    local noSetter = krol.feature.cursorNoSetter
    mt.__newindex = function(t, k, v)
        if noSetter then
            local f = setfenv(loadstring("Cursor[...] = nil", "=?"), { Cursor = krol.object({}, {}) })
            local _, m = pcall(f, k)
            error((string.gsub(tostring(m), "^%?:%d+: ", "")), 2)
        elseif k == "currentInv" and krol.feature.cursorCurrentInvNilOnly then
            -- (Games 22 to 25 and 01R, as the original allows: only nothing, which puts the item in hand back into the
            -- inventory.
            -- Games 20, 21 and D02 the same setter; games 19 and D01 have none.)
            -- (The error's words are the game's, from the package: packager rule "cursor-errors".)
            if v ~= nil then
                local w = krol.program_text("cursor-errors", "current_inv")
                error((w ~= nil and w ~= "") and w or "Cursor.currentInv can only be set to nil", 2)
            end
            KrolBoot.putBackHeld()
        elseif k == "currentInv" then
            heldItem = v
        else
            rawset(t, k, v)
        end
    end
end

-- The game's pointer shapes, as its start-up gives them: each a part of one picture and the point of it that
-- does the pointing, in a plain form and a "hot" one (shown over something that can be clicked). A record names
-- the shape to show while the pointer is on it, as `Cursor.Name` or `Cursor.Name.hot`.
local pointerPicture, pointerDefault = nil, nil
local nodePointers, nodeEdge = {}, nil  -- (games 22 to 25 and 01R: the node's pointers by name, and the margin the pointer is in)
KrolBoot.nodePointers = nodePointers  -- (games 26 to 32: the node's turning hotspots show them, see `KrolBoot.makeTurnSpots`)
CursorInit = {}
function CursorInit:Create(config)
    for name, shape in pairs(config or {}) do
        if name == "ovl" then
            pointerPicture = shape
        elseif name == "default" then
            pointerDefault = shape
        elseif name == "rightNode" or name == "leftNode" or name == "uturnNode" then
            nodePointers[name] = shape
        elseif type(shape) == "table" then
            local known = Cursor[name]
            -- (Games 26 to 32 give each shape as `source` and `activePt` in a picture it names (`ovl`), its lit form
            -- a shape of its own named "...Hot".)
            known.source, known.point = shape.regSrc or shape.source, shape.regActivePt or shape.activePt
            known.picture = type(shape.ovl) == "string" and shape.ovl or nil
            -- (`overrideInv`: shown over an item in hand, as the original does; see `KrolBoot.pointerShape`.)
            known.overrideInv = shape.overrideInv == true
            known.hot = { kind = "cursor", name = name, source = shape.hotSrc or known.source, point = shape.hotActivePt or known.point,
                          picture = known.picture, isHot = true, overrideInv = known.overrideInv }
            known.Hot = known.hot  -- (the scripts write it both ways)
            -- (Games 22 to 25 and 01R, as game 01R does: a shape's `Regular` is its plain form, and the lit form's
            -- `Hot` is itself.)
            if krol.feature.cursorRegularHot then setmetatable(known.hot, getmetatable(known)) end
        end
    end
end

-- (The later games give the shapes of the pointer while an item is held the same way, in a picture of
-- their own, each under the item it is for. Drawn while the item is in hand: see `KrolBoot.pointerShape`.)
local itemPointers = {}
function CursorInit:CreateInv(config)
    for item, shape in pairs(config or {}) do itemPointers[item] = shape end
end

