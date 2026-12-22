-- Part of the Krolmeister Project (2019-2026).
-- ── the inventory ──────────────────────────────────────────────────────────────────────────────────────────
-- Games 26 to 28: `InventoryInit:Create{ NAME = "<scene>" }` names the items, each with the scene it is looked at in;
-- every name is upper-cased. IsViewable (known, with a scene), Scene, Exists, Contains, Add (a known item not held, at
-- the end), Remove (taking it from the hand too), `current` (a new list of those held), the change counters and
-- `inHand` (set to an item held or to "", else left as it was); game 28 Clear too. Games 29 to 32 add Clear,
-- IsEquipped, EquipPoint, IsEnabled and `onFace`; their InventoryInit gives each item a table (equipPoint,
-- forceOnFlag, forceOffFlag).
-- Games 29 to 32, as in game 31: an item is enabled unless its forceOff condition (the brain's, by that name) is true
-- (no flags: enabled; both true at once the original's error line); each frame an item in the hand or on the face that
-- is not enabled is dropped from it, then every item whose forceOn condition is true is put in its equip point ("hand"
-- or "face", the original's words) in turn, the last keeping it, a second one there the original's error line. The hand
-- or face set: the same item, nothing; refused while the item there is forced on; "" empties it; else only an item
-- held, enabled and of that equip point. IsEquipped as in the hand or on the face; Add's second argument as above; All
-- every known item; the face's rule the hand's; kept with the game. Any other field set is an error. All gives the
-- items in byte order. (The save's key is this project's.)
do
    local inv = { known = {}, order = {}, held = {}, inHand = "", onFace = "", currentChangeCount = 0,
                  inHandChangeCount = 0, onFaceChangeCount = 0 }
    KrolBoot.inventory = inv
    local function up(name) return string.upper(tostring(name or "")) end
    local function holds(key)
        for i, n in ipairs(inv.held) do if n == key then return i end end
        return nil
    end
    InventoryInit = {}
    function InventoryInit:Create(t)
        for name, v in pairs(type(t) == "table" and t or {}) do
            local key = up(name)
            if inv.known[key] == nil then inv.order[#inv.order + 1] = key end
            inv.known[key] = v
        end
    end
    local function brainSays(name)
        if name == nil or Brain == nil then return false end
        local ok, v = pcall(function() return Brain[name] end)
        return ok and v == true
    end
    local methods = {
        Exists = function(_, name) return inv.known[up(name)] ~= nil end,
        Contains = function(_, name) return holds(up(name)) ~= nil end,
        Add = function(_, name, where)
            -- (Games 29 to 32: the second argument, none or the original's first word, the end; its second, the front;
            -- anything else the original's error, its two words read from that error's text.)
            local front = false
            if krol.feature.inventoryAddFront and where ~= nil then
                local words = {}
                for w in string.gmatch(krol.program_text("inventory", "add_where") or "", '"([^"]+)"') do words[#words + 1] = w end
                if #words == 2 then
                    if where == words[2] then front = true
                    elseif where ~= words[1] then programError("inventory", "add_where", 3) end
                else
                    front = where == "beginning"
                end
            end
            local key = up(name)
            if inv.known[key] == nil then krol.fallback("lua.inventory.add_unknown", tostring(key)) end
            if holds(key) or inv.known[key] == nil then return end
            if front then table.insert(inv.held, 1, key) else inv.held[#inv.held + 1] = key end
            inv.currentChangeCount = inv.currentChangeCount + 1
            KrolBoot.needsSave = true
        end,
        Remove = function(_, name)
            local key = up(name)
            local i = holds(key)
            if not i then return end
            table.remove(inv.held, i)
            inv.currentChangeCount = inv.currentChangeCount + 1
            KrolBoot.needsSave = true
            if inv.inHand == key then
                inv.inHand = ""
                inv.inHandChangeCount = inv.inHandChangeCount + 1
            end
            if krol.feature.inventoryFace and inv.onFace == key then
                inv.onFace = ""
                inv.onFaceChangeCount = inv.onFaceChangeCount + 1
            end
        end,
        All = function() return KrolBoot.byteOrder(inv.order) end,
    }
    if krol.feature.inventoryViewable then
        methods.IsViewable = function(_, name)
            local s = inv.known[up(name)]
            return type(s) == "string" and s ~= ""
        end
        methods.Scene = function(_, name)
            local s = inv.known[up(name)]
            return type(s) == "string" and s or ""
        end
        -- (Game 28: Clear empties the hand, as setting it to "" does, then the list.)
        if krol.feature.inventoryClear then
            methods.Clear = function()
                inv.inHand = ""
                inv.inHandChangeCount = inv.inHandChangeCount + 1
                inv.held = {}
                inv.currentChangeCount = inv.currentChangeCount + 1
                KrolBoot.needsSave = true
            end
        end
    else
        methods.Clear = function()
            inv.held = {}
            inv.inHand, inv.onFace = "", ""
            inv.currentChangeCount = inv.currentChangeCount + 1
            KrolBoot.needsSave = true
        end
        methods.EquipPoint = function(_, name)
            local e = inv.known[up(name)]
            return type(e) == "table" and e.equipPoint or nil
        end
        methods.IsEquipped = function(_, name)
            local key = up(name)
            return key ~= "" and (inv.inHand == key or inv.onFace == key)
        end
        methods.IsEnabled = function(_, name) return KrolBoot.itemEnabled(inv.known[up(name)]) end
    end
    function KrolBoot.itemEnabled(e)
        return not (type(e) == "table" and e.forceOffFlag ~= nil and brainSays(e.forceOffFlag))
    end
    local function forcedOn(key)
        local e = inv.known[key]
        return type(e) == "table" and e.forceOnFlag ~= nil and brainSays(e.forceOnFlag)
    end
    local pointOf = { inHand = "hand", onFace = "face" }
    local function worn(field, key)
        inv[field] = key
        inv[field .. "ChangeCount"] = inv[field .. "ChangeCount"] + 1
        KrolBoot.needsSave = true
    end
    local function setWorn(field, v)
        local key = up(v)
        if key == inv[field] then return end
        if krol.feature.inventoryEquipPoints then
            if inv[field] ~= "" and forcedOn(inv[field]) then return end
            if key ~= "" then
                local e = inv.known[key]
                local point = krol.program_text("inventory", pointOf[field])
                if not holds(key) or not KrolBoot.itemEnabled(e) then return end
                if point ~= "" and not (type(e) == "table" and e.equipPoint == point) then return end
            end
            return worn(field, key)
        end
        if key == "" or holds(key) then worn(field, key) end
    end
    -- (Games 29 to 32: each frame's update. Both conditions of an item true is the original's error line; then, for the
    -- hand and the face, every forced item of that equip point is worn in turn, the last one found keeping the place,
    -- each one after the first the original's error line naming it and the one before. Each error line ends the
    -- original at the next frame.)
    function KrolBoot.inventoryTick()
        if not krol.feature.inventoryForcedItems then return end
        for _, key in ipairs(inv.order) do
            local e = inv.known[key]
            if type(e) == "table" and e.forceOffFlag ~= nil and forcedOn(key) and brainSays(e.forceOffFlag) then
                errorLine(word("inventory", "both_forced_where", ""), string.format(word("inventory", "both_forced", "item flags %s and %s are both true"),
                                            tostring(e.forceOnFlag), tostring(e.forceOffFlag)))
            end
        end
        for _, field in ipairs({ "inHand", "onFace" }) do
            if inv[field] ~= "" and not KrolBoot.itemEnabled(inv.known[inv[field]]) then worn(field, "") end
        end
        for _, field in ipairs({ "inHand", "onFace" }) do
            local point = krol.program_text("inventory", pointOf[field])
            local last = nil
            for _, key in ipairs(inv.order) do
                local e = inv.known[key]
                if point ~= "" and type(e) == "table" and e.equipPoint == point and forcedOn(key) then
                    if last ~= nil then
                        errorLine(word("inventory", "forced_where", ""), string.format(word("inventory", "forced_" .. point, "item %s forced where %s is forced"), key, last))
                    end
                    if inv[field] ~= key then worn(field, key) end
                    last = key
                end
            end
        end
    end
    Inventory = setmetatable({}, {
        __index = function(_, k)
            if methods[k] then return methods[k] end
            if k == "current" then
                local out = {}
                for i, key in ipairs(inv.held) do out[i] = key end
                return out
            end
            if k == "inHand" or k == "currentChangeCount" or k == "inHandChangeCount" then return inv[k] end
            if krol.feature.inventoryFace and (k == "onFace" or k == "onFaceChangeCount") then return inv[k] end
            return nil
        end,
        __newindex = function(_, k, v)
            if k == "inHand" or (krol.feature.inventoryFace and k == "onFace") then return setWorn(k, v) end
            programError("inventory", "set_field", 2, tostring(k))
        end,
    })
    -- The item in hand at the pointer: while the main stream is not paused and an item is in the hand, the pointer
    -- shape of the item's name (whatever its capitals), when the start-up gives one, is drawn at the pointer by its own
    -- active point, and the pointer's shape over it (see `pointerDraw`, prelude/77_game_pointer.lua).
    function KrolBoot.handPointer()
        if inv.inHand == "" or mainStream.paused == true then return nil end
        local shape = Cursor[inv.inHand]
        if type(shape) == "table" and type(shape.source) == "userdata" then return shape end
        return nil
    end
end

