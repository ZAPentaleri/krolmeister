-- Part of the Krolmeister Project (2019-2026).
-- ── the interface's elements for the modern view (DD-036) ──
-- Every static element of the game's interface (its strips' buttons, its dialogs, its counters) is reported in one
-- vocabulary of roles that every engine shares (the chunk engine's Engine::uiFacts, docs/modern-ui-interface.md), each
-- with the same fields: role, kind, the action that presses it, shown, enabled, open, page, news, icon, value and
-- currency. Their state is the game's own interface's, as its scripts show, hide, enable and disable it.
-- (The role of a name of the game's interface: a button's name less its "Show" or "Hide", a dialog's panel less its
-- "Dialog"; "" for what is not a static element. Some go by their names alone.)
KrolBoot.uiRoles = {
    inv = "inventory", inventory = "inventory", journal = "journal", scrapbook = "journal", notes = "journal",
    tasklist = "tasks", expandedgoal = "tasks", cellphone = "phone", walkies = "phone", gps = "map", map = "map",
    penny = "money", purse = "money", coinpurse = "money", options = "options", save = "save", load = "load",
    quitgame = "quit", exitquery = "query", savequery = "query", saveoverwrite = "query", quitmenu = "query",
    mainmenu = "menu", mainmenupuz = "menu", mainmenuarcade = "menu", help = "help", expandedhints = "hint",
    expandedhints2 = "hint", expandedhints3 = "hint", cheat = "cheat", console = "debug", watch = "debug", time = "clock",
    paperdoll = "wardrobe", whistle = "tool", guava = "tool", sailingmanual = "manual",
    -- (As each one's script uses it: game 19's whistle plays a tune (in the paddock the one that herds the sheep) and
    -- game 20's guava is eaten from its close-up, each kept on the strip for use; game 20's walkie-talkie begins the
    -- calls and its sailing manual opens the book. The help-making buttons (game 20's for the metal detector and the
    -- digging, game 22's for a puzzle) show or hide their message, the puzzle's help; the messages are what they show.
    -- Game 25's forced-switch strip is a red cover drawn over the lower strip while a switch of character is forced,
    -- with no use of its own: no element.)
    makehelpicon = "puzzle-help", makedethelpicon = "puzzle-help", makehelpmessage = "puzzle-help", makedethelpmessage = "puzzle-help",
    makedighelpmessage = "puzzle-help", makedigbhelpmessage = "puzzle-help", lowerforcedcharswitch = "", upperforcedcharswitch = "",
}
-- (The help-making buttons' messages: shown as dialogs, not pressed.)
KrolBoot.uiMessages = { makehelpmessage = true, makedethelpmessage = true, makedighelpmessage = true, makedigbhelpmessage = true }
function KrolBoot.uiWhat(name)
    local what = string.lower(tostring(name or ""))
    what = string.match(what, "^show(.+)$") or string.match(what, "^hide(.+)$") or what
    for _, t in ipairs({ "dialog", "container", "btn", "button" }) do
        if #what > #t and string.sub(what, -#t) == t then what = string.sub(what, 1, -#t - 1) end
    end
    return what
end
function KrolBoot.uiRole(name) return KrolBoot.uiRoles[KrolBoot.uiWhat(name)] or "" end
-- (The platform's numbers for the game's own buttons: the inventory 1, the journal 2, the phone 3, the task list 17, a
-- menu 0 (the platform's own menu, as the bar's has always been), the money's button 30, any other from 20 in the order
-- first met, kept for the sitting.)
KrolBoot.uiActions = { inv = 1, journal = 2, cellphone = 3, tasklist = 17 }
KrolBoot.uiNextAction = 20
function KrolBoot.uiAction(what, role)
    if role == "menu" then return 0 end
    if role == "money" then return 30 end
    local n = KrolBoot.uiActions[what]
    if not n then
        n = KrolBoot.uiNextAction
        if n == 30 then n = 31 end
        KrolBoot.uiNextAction = n + 1
        KrolBoot.uiActions[what] = n
    end
    return n
end
-- The buttons: those of the strips along the screen's edges (the panels whose backgrounds are mattes) and any panel's
-- "Show"/"Hide" button, a button and its twin as one element (shown while either is, open while its "Hide" is the one
-- shown).
function KrolBoot.uiButtons()
    local groups, order = {}, {}
    for _, p in ipairs(panels) do
        local bg = string.lower(p.bg and tostring(p.bg.c.name) or "")
        local strip = string.find(bg, "matte", 1, true) ~= nil
        for _, w in ipairs(p.list) do
            local name = tostring(w.c.name or "")
            local lower = string.lower(name)
            local twin = string.find(lower, "^show") or string.find(lower, "^hide")
            if w.kind == "Button" and name ~= "" and (strip or twin) then
                local what = KrolBoot.uiWhat(name)
                local g = groups[what]
                if not g then
                    g = { what = what, members = {} }
                    groups[what] = g
                    order[#order + 1] = g
                end
                g.members[#g.members + 1] = { w = w, p = p, hide = string.find(lower, "^hide") ~= nil }
            end
        end
    end
    local out = {}
    for _, g in ipairs(order) do
        local role = KrolBoot.uiRoles[g.what] or "other"
        local message = KrolBoot.uiMessages[g.what] == true
        local e = { role = role, kind = message and "dialog" or "button", action = (message or role == "") and -1 or KrolBoot.uiAction(g.what, role), shown = false,
                    enabled = false, open = false,
                    icon = (role == "other" or role == "tool" or role == "manual" or role == "map") and g.what or "", members = g.members }
        if role == "money" and type(krol.money) == "table" then e.icon = krol.money.icon end
        for _, m in ipairs(g.members) do
            if not m.w.hidden and m.p.visible then
                e.shown = true
                e.enabled = e.enabled or (m.w.enabled ~= false and m.p.enabled ~= false)
                e.open = e.open or m.hide or message
                -- (Something new behind it while the game flashes it, as its scripts flash a button to draw the eye:
                -- games 24's and 25's phone at a text message.)
                e.news = e.news or (m.w.flashing ~= nil and m.w.flashing ~= false)
                if not message then e.press = m end
            end
        end
        if message then e.icon = "" end
        -- (Game 21: the phone has something new while its own list of new messages (those the player has yet to
        -- open), kept by its scripts as the new marks of "PHONE_Messages", holds any; the original's button itself
        -- shows no mark, the phone opening on its messages.)
        if role == "phone" and krol.feature.phoneNewsFromMessages then
            local messages = Load:Data("PHONE_Messages")
            e.news = type(messages) == "table" and type(messages.new) == "table" and #messages.new > 0
        end
        if role ~= "" then out[#out + 1] = e end
    end
    return out
end
-- The dialogs: the panels named as dialogs or menus (and the Dossier games' expanded goal and hints), open while shown.
function KrolBoot.uiDialogs()
    local out, seen = {}, {}
    for _, p in ipairs(panels) do
        local name = p.bg and tostring(p.bg.c.name) or ""
        local lower = string.lower(name)
        local role = KrolBoot.uiRole(name)
        local named = string.find(lower, "dialog$") or string.find(lower, "menu$") or string.find(lower, "^expanded")
        if named and role ~= "" and not seen[lower] then
            seen[lower] = true
            out[#out + 1] = { role = role, kind = "dialog", action = -1, shown = p.visible == true, enabled = true, open = p.visible == true }
        end
    end
    return out
end
-- Whether the game shows its money now, as the package says where: on its button (shown while the game shows it,
-- games 22 and 24), on an item of the inventory (while it is carried, games 23 and 29); the amount as the game's table
-- holds it.
function KrolBoot.moneyShown()
    local money = krol.money
    if type(money) ~= "table" then return false end
    if money.button ~= nil and money.button ~= "" then
        local w = widgets[string.lower(money.button)]
        if not (w and not w.hidden and w.panel and w.panel.visible) then return false end
    end
    if money.item ~= nil and money.item ~= "" then
        if KrolBoot.inventoryCarries then return KrolBoot.inventoryCarries(money.item) == true end
        local found = false
        for _, name in ipairs(KrolBoot.heldInOrder()) do found = found or string.lower(tostring(name)) == string.lower(money.item) end
        if not found then return false end
    end
    return true
end
-- Whether the game's menu can be opened now as the classic view opens it (DD-034): games 26 to 32, the frame's menu
-- button as `KrolBoot.recordUiElements` reports it; the others, the strips' own menu button where they have one, else
-- their Save button, else their Load, Options or Quit button: one of them shown and enabled on a panel shown and
-- enabled, with no panel shown in front of it taking a click at its middle (games 22 to 25 and 01R: a control under it,
-- or the panel's rectangle keeping clicks, see `KrolBoot.panelKeepsPointer`; the others: a control proper under it,
-- shown, and enabled on a panel enabled, or a scroll bar). With none of these buttons, the platform's own menu stands.
-- (`buttons`: `KrolBoot.uiButtons()` where already at hand.)
function KrolBoot.menuOpenable(buttons)
    if KrolBoot.recordUiElements then
        for _, e in ipairs(KrolBoot.recordUiElements()) do
            if e.role == "menu" then return e.shown == true and e.enabled == true end
        end
        return false
    end
    local function covered(w, p)
        if sceneOwned(p) then return false end
        local o = widgetRect(w)
        if not o then return false end
        local x, y = (o.left + o.right) / 2, (o.top + o.bottom) / 2
        local at
        for i = 1, #panels do
            if panels[i] == p then at = i end
        end
        if not at then return false end
        for i = #panels, at + 1, -1 do
            local q = panels[i]
            if q.visible then
                local qx, qy = panelPoint(q, x, y)
                if krol.feature.upperPanelCapturesClicks then
                    if KrolBoot.panelKeepsPointer(q, qx, qy) then return true end
                else
                    for j = 1, #q.list do
                        local v = q.list[j]
                        if not v.hidden and not KrolBoot.plainKinds[v.kind] and inRect(widgetRect(v), qx, qy)
                           and (v.kind == "ScrollBar" or (v.enabled ~= false and q.enabled ~= false)) then return true end
                    end
                end
            end
        end
        return false
    end
    buttons = buttons or KrolBoot.uiButtons()
    for _, role in ipairs({ "menu", "save", "load", "options", "quit" }) do
        local found = false
        for _, e in ipairs(buttons) do
            if e.role == role then
                found = true
                for _, m in ipairs(e.members or {}) do
                    if not m.w.hidden and m.p.visible and m.w.enabled ~= false and m.p.enabled ~= false and not covered(m.w, m.p) then return true end
                end
            end
        end
        if found then return false end
    end
    return true
end
function KrolBoot.uiElements()
    local out = KrolBoot.uiButtons()
    local menu = false
    local openable = KrolBoot.menuOpenable(out)
    for _, e in ipairs(out) do
        menu = menu or e.role == "menu"
        if e.role == "menu" then e.enabled = openable end
    end
    -- (The platform's own menu stands for the game's where the game's strips have no menu button of their own,
    -- enabled while the game's own way into its menu would take a click, `KrolBoot.menuOpenable`.)
    -- (Games 26 to 32 report their own, KrolBoot.recordUiElements.)
    if not menu and not KrolBoot.recordUiElements then table.insert(out, 1, { role = "menu", kind = "button", action = 0, shown = true, enabled = openable, open = KrolBoot.modernMenu == true }) end
    -- (The inventory's pop-up, while it is up, is closed as the game's own button for the inventory closes it, a press
    -- of that button: its action is the button's, where the game's strips have one shown to press.)
    local invButton
    for _, e in ipairs(out) do
        if e.role == "inventory" and e.kind == "button" and e.shown and e.enabled and e.press then invButton = e end
    end
    for _, e in ipairs(KrolBoot.uiDialogs()) do
        if e.role == "inventory" and e.open and invButton then e.action = invButton.action end
        out[#out + 1] = e
    end
    if KrolBoot.recordUiElements then
        for _, e in ipairs(KrolBoot.recordUiElements()) do out[#out + 1] = e end
    end
    local money = krol.money
    if type(money) == "table" and type(VarTable) == "table" then
        -- (Its action: the game's own button for it, where it has one, as a click on that. Game 19's purse is a
        -- read-out, not a button: nothing to press.)
        local w = money.button ~= nil and money.button ~= "" and widgets[string.lower(money.button)] or nil
        local button = w and w.kind ~= "VarStatic" and 30 or -1
        out[#out + 1] = { role = "money", kind = "counter", action = button, shown = KrolBoot.moneyShown(), enabled = true, open = false,
                          value = tostring(math.floor(tonumber(VarTable[money.var]) or 0)), currency = money.currency, icon = money.icon }
    end
    -- (The other amounts the strips show (games 19 and 20, as their strips' scripts make them): each read-out of a
    -- variable on a strip along the screen's edge, game 19's sheep penned and game 20's guavas (Nancy's and George's)
    -- and air, a counter of the role "count", shown while the game shows it, its value the variable the read-out's
    -- script binds it to as it loads (its "setText" to Engine_Index, asked of the script once and kept) and its icon
    -- the read-out's own name. The money's read-out is the money's counter above.)
    local function boundVar(w)
        if w.krolVar == nil then
            w.krolVar = false
            local f = w.c.onEvent
            if type(f) == "function" and type(Message) == "table" then
                local send = Message.Send
                Message.Send = function(_, verb, to, _, name)
                    if verb == "setText" and to == "Engine_Index" and type(name) == "string" then w.krolVar = name end
                end
                pcall(f, "load", 0, "")
                Message.Send = send
            end
        end
        return w.krolVar or nil
    end
    local moneyName = type(money) == "table" and string.lower(tostring(money.button or "")) or ""
    for _, p in ipairs(panels) do
        local bg = string.lower(p.bg and tostring(p.bg.c.name) or "")
        if string.find(bg, "matte", 1, true) then
            for _, w in ipairs(p.list) do
                local name = string.lower(tostring(w.c.name or ""))
                if w.kind == "VarStatic" and name ~= "" and name ~= moneyName then
                    local icon = string.match(name, "^show(.+)$") or name
                    icon = string.match(icon, "^(.-)var$") or icon
                    local var = boundVar(w)
                    local n = var and type(VarTable) == "table" and tonumber(KrolBoot.storeOf(VarTable)[var]) or nil
                    out[#out + 1] = { role = "count", kind = "counter", action = -1, shown = not w.hidden and p.visible == true,
                                      enabled = true, open = false, value = n and tostring(math.floor(n)) or tostring(w.value or ""), icon = icon }
                end
            end
        end
    end
    return out
end

-- What shows: "menu" while the platform's menu is up; "game" while the game is played with its bar up and
-- nothing of the interface showing that reaches outside the scene's part of the screen (a dialog, the dimming
-- behind one); otherwise "other", and the whole screen is shown as the game draws it.
local function screenNow()
    if KrolBoot.modernMenu then return "menu" end
    -- (Games 26 to 32: their interface is records, not panels; see KrolBoot.screenNow.)
    if KrolBoot.screenNow then return KrolBoot.screenNow() end
    local buttons, bar = barButtons()
    if not bar or not bar.visible or #buttons == 0 then return "other" end
    local l, t, r, b = viewRect()
    for _, p in ipairs(panels) do
        if p.visible and p ~= bar and p.bg and not KrolBoot.modernHides(p) then
            local o = widgetRect(p.bg)
            if o and sceneOwned(p) then
                o = Rect:New(sceneView.x + o.left * sceneView.s, sceneView.y + o.top * sceneView.s,
                             sceneView.x + o.right * sceneView.s, sceneView.y + o.bottom * sceneView.s)
            end
            if o and o.right > o.left and o.bottom > o.top then
                -- (Within two of the screen's dots: the scene's part ends a quarter of a dot into the strip below.)
                local inside = o.left >= l - 2 and o.top >= t - 2 and o.right <= r + 2 and o.bottom <= b + 2
                local outside = o.bottom <= t + 2 or o.top >= b - 2 or o.right <= l + 2 or o.left >= r - 2
                if not inside and not outside then return "other" end
            end
        end
    end
    return "game"
end

-- (The conversation's replies on offer now, in the order shown: the buttons of its set that show.)
local function replies()
    local out = {}
    local convo = widgets["convodialog"]
    if not (convo and convo.panel.visible) then return out end
    for _, w in ipairs(convo.panel.list) do
        if w.kind == "RadioButton" and not w.hidden and w.enabled then out[#out + 1] = w end
    end
    return out, convo.panel
end

