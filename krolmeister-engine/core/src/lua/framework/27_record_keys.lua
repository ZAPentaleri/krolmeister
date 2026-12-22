-- Part of the Krolmeister Project (2019-2026).
-- ── keys to records ───────────────────────────────────────────────────────────────────────────────────────
-- Three passes, each walking the records by keyZ from the highest down (of equal keyZ the later made first, the
-- prelude's walk from the front), the first taker ending it. Each frame the key move: the first enabled edit box, or
-- override whose OnKeyMove answers yes, has the key focus. A key going down: an override takes it if its
-- OnKeyDown(this, key) answers yes; an enabled edit box takes its editing keys; a sink taking keys takes it; a summary
-- with a background takes the left, right and down arrows (a node's turning, `KrolBoot.makeTurnSpots`). A
-- character: an override's OnChar(this, char) the same; the edit box with the key focus; a sink. No key coming up is
-- told. As in the original: a held key's every repeat is a key-down pass (the platforms deliver Windows' repeats as
-- downs); F10, once down, stays held until the next start-up (the held set is emptied only there); no key is kept for
-- the original while a game runs (Krolmeister's own menu keys aside); Tab is the character 9 and Ctrl with a letter its
-- code 1 to 26, as Windows makes them (made here from the keys). A change of key-focus claimer tells the old one
-- "LoseKeyFocus" and the new one "GainKeyFocus". (Escape and F10 asking to leave before the first start-up has run: a
-- moment the player cannot meet here, so left out as no game behavior.) The messages' sender is the scene graph's root
-- node, made at the original's start, by its own unique alias.
-- Game 32: a hotspot given keys by `AddKey(k)` (k read as `Key:IsDown` reads it; a set, a key twice
-- kept once) is marked by the key move when the walk reaches it before it stops (a record of higher keyZ taking the
-- key focus keeps it unmarked). Each frame after it, the key step: marked, enabled and not held by the pointer (unless
-- already down by its keys), it is down while any of its keys is held, going down told OnKeyDown(this), coming up
-- OnKeyUp(this) and then its going, as after OnLeftUp; otherwise, if it was down by its keys, OnLoseKeyFocus(this).
-- `RemoveKey(k)` takes a key out, the last one with that loss first. Both answer nothing. In the frame just after the
-- window becomes active it is as if not marked (`KrolBoot.windowJustActivated`, from the platform's activation).
ui.keys = { focus = nil, sender = Hub.root }
Hub.aliases[ui.keys.sender] = { message = true }
ui.keyed = setmetatable({}, { __mode = "k" })
function KrolBoot.keyCode(k)
    if type(k) == "number" then return k end
    if type(k) == "string" and #k == 1 then
        local b = string.byte(k)
        return b >= 128 and b - 256 or b
    end
    return 0
end
function ui.loseKey(u, r)
    if r.krolKeyDown then
        r.krolKeyDown = false
        ui.hook(u, r, "loseKey")
    end
end
if krol.feature.hotspotKeys then
    function Methods:AddKey(k)
        local r = krol.backing(self)
        r.krolKeys = r.krolKeys or {}
        r.krolKeys[KrolBoot.keyCode(k)] = true
        ui.keyed[self] = true
    end
    function Methods:RemoveKey(k)
        local r = krol.backing(self)
        local keys = r.krolKeys
        if keys == nil then return end
        keys[KrolBoot.keyCode(k)] = nil
        if next(keys) == nil then
            ui.loseKey(self, r)
            r.krolKeys, r.krolReached = nil, nil
            ui.keyed[self] = nil
        end
    end
end
function ui.keyStep()
    local list = {}
    for u in pairs(ui.keyed) do list[#list + 1] = u end
    local held = krol.keyState.held
    for _, u in ipairs(list) do
        local r = krol.backing(u)
        if not alive(r) or r.krolKeys == nil then
            ui.keyed[u] = nil
        elseif r.krolReached and r.enabled ~= false and not KrolBoot.windowJustActivated and not (r.down and not r.krolKeyDown) then
            local down = false
            for code in pairs(r.krolKeys) do
                if held[code] then
                    down = true
                    break
                end
            end
            if down and not r.krolKeyDown then
                r.krolKeyDown = true
                ui.hook(u, r, "keyDown")
            elseif not down and r.krolKeyDown then
                r.krolKeyDown = false
                ui.hook(u, r, "keyUp")
            end
        else
            r.krolReached = false
            ui.loseKey(u, r)
        end
    end
end
function ui.keyFocusPass()
    local name = nil
    for u in pairs(ui.keyed) do krol.backing(u).krolReached = false end
    for _, e in ipairs(krol.keyState.frontToBack(false)) do
        local r = e.r
        if r.krolKeys then r.krolReached = true end
        if r.krolActive and not r.done and r.enabled ~= false then
            -- (An edit box claims the focus while enabled; games 28 to 32 while also visible.)
            if r.kind == "EditBox" and (krol.feature.editBoxKeysWhileHidden or r.visible ~= false) then name = r.uniqueAlias break end
            if r.kind == "Override" and type(r.OnKeyMove) == "function" and ui.call(e.u, r, r.OnKeyMove) == true then
                name = r.uniqueAlias
                break
            end
        end
    end
    if name ~= ui.keys.focus then
        local old = ui.keys.focus
        ui.keys.focus = name
        -- (The old claimer is told "LoseKeyFocus" and the new one "GainKeyFocus" through the hub, as the original's own
        -- messages to a record's `Receive(this, sender, action)`; an edit box takes them itself, its caret restarted.)
        local function tell(who, what)
            local u = ui.named(who)
            if u == nil then return end
            local r = krol.backing(u)
            if r.kind == "EditBox" then
                if what == "gain_key_focus" then ui.caretTo(r, r.krolCaret or 0) end
                return
            end
            local action = krol.program_text("hub", what)
            if action ~= "" then Hub.deliver(ui.keys.sender, who, action) end
        end
        tell(old, "lose_key_focus")
        tell(name, "gain_key_focus")
    end
end
-- (The edit box: a key down reaches it while enabled, games 28 to 32 while also visible; a character reaches the box
-- with the key focus, games 31 and 32 while also enabled and visible, 26 to 30 by the focus alone, and is taken there
-- whatever the box does with it: nothing below is told.)
function ui.keyWalk(kind, value)
    for _, e in ipairs(krol.keyState.frontToBack(false)) do
        local r = e.r
        if r.kind == "EditBox" and kind ~= "down" and r.krolActive and not r.done and r.uniqueAlias == ui.keys.focus
            and (krol.feature.editBoxCharsByFocusAlone or (r.enabled ~= false and r.visible ~= false)) then
            ui.editChar(e.u, r, value)
            return
        end
        if r.krolActive and not r.done and r.enabled ~= false then
            if r.kind == "Override" then
                local f = kind == "down" and r.OnKeyDown or r.OnChar
                if type(f) == "function" and ui.call(e.u, r, f, value) == true then return end
            elseif r.kind == "EditBox" then
                if kind == "down" and (krol.feature.editBoxKeysWhileHidden or r.visible ~= false) and ui.editKey(e.u, r, value) then return end
            elseif r.kind == "Sink" and r.handleKeys ~= false then
                return
            elseif r.kind == "Summary" and kind == "down" and krol.feature.nodeTurnSpots and KrolBoot.summaryOpen(r) then
                -- (A summary with a background takes the arrow keys of a node's turning, one of a single frame too;
                -- see `KrolBoot.makeTurnSpots`.)
                if KrolBoot.nodeTurnKey(r, value) then return end
            end
        end
    end
end
function KrolBoot.keyPass(keys)
    local held = krol.keyState.held
    for _, code in ipairs(keys or {}) do
        local number = math.abs(code)
        if code > 0 then
            held[number] = true
            local key = krol.keyState.named[number] and number or string.char(number % 256)
            ui.keyWalk("down", key)
            if number == 9 then
                ui.keyWalk("char", "\t")
            elseif held[17] and number >= 0x41 and number <= 0x5a then
                ui.keyWalk("char", string.char(number - 0x40))
            end
        elseif number ~= 0x79 then
            held[number] = nil
        end
    end
    return false
end
-- (The characters typed in the frame, but the control ones, which come from the keys above.)
function ui.typedTick()
    for ch in string.gmatch(krol.typed() or "", ".") do
        if string.byte(ch) >= 32 then ui.keyWalk("char", ch) end
    end
end
-- The sink: while enabled and visible, with handleMouse it takes every pointer event inside its onScreen (in its own
-- space; the viewport's when not given), with handleKeys every key; records behind it get none. Its pointer is the
-- package's named one, shown by the cursor pass (see `KrolBoot.cursorPass`).
function AR:Sink(t)
    if type(t) ~= "table" then programError("ar-fields", "table_expected", 3) end
    local u = inner.make("Sink", t)
    local r = krol.backing(u)
    if r.handleMouse == nil then r.handleMouse = true end
    if r.handleKeys == nil then r.handleKeys = true end
    if r.cursor == nil then
        local name = krol.program_text("sink", "cursor")
        if name ~= nil and name ~= "" then r.cursor = name end
    end
    if r.onScreen == nil then r.onScreen = Rect:New(Viewport.size.left, Viewport.size.top, Viewport.size.right, Viewport.size.bottom) end
    return u
end
function KrolBoot.sinkTakes(r, x, y)
    return r.enabled ~= false and r.visible ~= false and r.handleMouse ~= false and pointerIn(r, r.onScreen, x, y)
end
function KrolBoot.sinkCutsKeys(list)
    for i, e in ipairs(list) do
        local r = e.r
        if r.kind == "Sink" and r.krolActive and r.enabled ~= false and r.visible ~= false and r.handleKeys ~= false then
            local out = {}
            for j = 1, i do out[j] = list[j] end
            return out
        end
    end
    return list
end
-- The button, check box and radio button: `hs` required; their hotspot, overlays and text become their children (base
-- overlay at z -1, a selected overlay at 1, the text at 1 in a button, at 2 in the others, the rest at 0). The overlay
-- rule, each frame and at each of their events: over and held down, downOvl shows; over only, overOvl; neither, upOvl;
-- the other two hide (a missing one passed over); selectedOvl shows while selected. A button and a radio button color
-- those overlays and the text baseColor while enabled, else disabledColor; a check box keeps its colors and colors
-- nothing. An overlay is shown or hidden by the set-active step.
-- Game 32's button counts its hotspot down by its keys as over and as held, and not held while its OnUp runs.
-- Every child named in the making table is made a slave.
function ui.overlays(r)
    local hs = r.hs and krol.backing(r.hs)
    local over, held = hs ~= nil and hs.mouseOver == true, hs ~= nil and hs.down == true
    if krol.feature.buttonHeldByKeys and r.kind == "Button" then
        local byKey = hs ~= nil and hs.krolKeyDown == true
        over, held = over or byKey, (byKey or held) and not r.krolInUp
    end
    local show = { upOvl = not over, overOvl = over and not held, downOvl = over and held }
    if r.kind ~= "Button" then show.selectedOvl = r.isSelected == true end
    local colored = r.kind ~= "CheckBox"
    local color = r.enabled ~= false and r.baseColor or r.disabledColor
    for name, on in pairs(show) do
        local o = r[name]
        if o ~= nil then
            local orr = krol.backing(o)
            if orr.localEnabled ~= on or orr.localVisible ~= on or orr.localPaused ~= not on or orr.done then setActive(orr, on) end
            if colored and type(color) == "userdata" then orr.modColor = color end
        end
    end
    if colored and type(color) == "userdata" and r.text ~= nil then krol.backing(r.text).modColor = color end
end
-- (A record made a child of an interface record at a depth of its own; `slave` for one named in the making table.)
function ui.child(u, c, z, slave)
    Methods.Attach(u, c)
    local cr = krol.backing(c)
    cr.z, cr.keyZ = z, z
    if slave then cr.krolSlave = true end
    return cr
end
function ui.made(kind, t, depths)
    if type(t) ~= "table" then programError("ar-fields", "table_expected", 4) end
    local group = kind == "Button" and "button" or kind == "CheckBox" and "checkbox" or "radio"
    if t.hs == nil then programError(group, "no_hs", 4) end
    if kind == "RadioButton" and t.groupName == nil then programError(group, "no_group", 4) end
    local u = inner.make(kind, t)
    for _, name in ipairs({ "hs", "upOvl", "downOvl", "overOvl", "baseOvl", "selectedOvl", "text" }) do
        if t[name] ~= nil then ui.child(u, t[name], depths[name] or 0, true) end
    end
    owned(t.hs, u)
    return u, krol.backing(u)
end
function AR:Button(t)
    local u, r = ui.made("Button", t, { baseOvl = -1, text = 1 })
    ui.overlays(r)
    return u
end
-- (Its hotspot's events: either button going down its OnDown (from game 31 `isLeft` set first, yes for the left),
-- coming up over it its OnUp, and the pointer over, gone and the focus lost; no drag and no going.)
-- (Game 32: its hotspot's keys going down its OnDown, isLeft untouched; coming up its OnUp; see `ui.hook`.)
ui.holderHooks.Button = function(u, r, hook)
    if krol.feature.buttonIsLeft and (hook == "leftDown" or hook == "rightDown") then r.isLeft = hook == "leftDown" end
    ui.overlays(r)
    if hook == "leftDown" or hook == "rightDown" or hook == "keyDown" then ui.call(u, r, r.OnDown)
    elseif hook == "leftUp" or hook == "rightUp" or hook == "keyUp" then
        r.krolInUp = true
        ui.call(u, r, r.OnUp)
        r.krolInUp = nil
    elseif plainHooks[hook] and (hook == "over" or hook == "leave" or hook == "lose") then ui.call(u, r, r[plainHooks[hook]]) end
end
-- The check box: let go over it, it is selected if it was not (OnSelect), else no longer (OnDeselect); `isSelected`
-- set does the same, only on a change. Made selected, it is selected at once.
function ui.select(u, r)
    if r.kind == "RadioButton" then return KrolBoot.radioSelect(u, r) end
    if r.isSelected then return end
    r.isSelected = true
    ui.overlays(r)
    ui.call(u, r, r.OnSelect)
end
function ui.deselect(u, r)
    if r.kind == "RadioButton" then return KrolBoot.radioDeselect(u, r) end
    if not r.isSelected then return end
    r.isSelected = false
    ui.overlays(r)
    ui.call(u, r, r.OnDeselect)
end
function ui.setSelected(u, r, v)
    if v then ui.select(u, r) else ui.deselect(u, r) end
end
function AR:CheckBox(t)
    local u, r = ui.made("CheckBox", t, { baseOvl = -1, selectedOvl = 1, text = 2 })
    r.isSelected = false
    if t.isSelected == true then ui.select(u, r) end
    ui.overlays(r)
    return u
end
ui.holderHooks.CheckBox = function(u, r, hook)
    ui.overlays(r)
    if hook == "leftDown" or hook == "rightDown" then ui.call(u, r, r.OnDown)
    elseif hook == "leftUp" or hook == "rightUp" then
        if r.isSelected then ui.deselect(u, r) else ui.select(u, r) end
    elseif hook == "over" or hook == "leave" or hook == "lose" then ui.call(u, r, r[plainHooks[hook]]) end
end
-- The radio button: `groupName` required. Selecting it sends the original's `Deselect` to the group's name (the one
-- selected takes it) and takes the name for itself; deselecting it lets the name go. Let go over it, it is selected
-- (never deselected so); `isSelected` set selects it or not; made with initiallySelected, selected at the end.
function KrolBoot.radioSelect(u, r)
    if r.isSelected then return end
    local group = r.groupName
    if type(group) == "string" then
        local h = holderOf(group)
        if h and h.u and h.u ~= u then
            local action = krol.program_text("radio", "deselect")
            if action ~= "" then Hub.deliver(r.uniqueAlias, group, action)
            else KrolBoot.radioDeselect(h.u, krol.backing(h.u)) end
        end
        Methods.RegisterAlias(u, group)
    end
    r.isSelected = true
    ui.overlays(r)
    ui.call(u, r, r.OnSelect)
end
function KrolBoot.radioDeselect(u, r)
    if not r.isSelected then return end
    if type(r.groupName) == "string" then Methods.DeregisterAlias(u, r.groupName) end
    r.isSelected = false
    ui.overlays(r)
    ui.call(u, r, r.OnDeselect)
end
function AR:RadioButton(t)
    local u, r = ui.made("RadioButton", t, { baseOvl = -1, selectedOvl = 1, text = 2 })
    r.isSelected = false
    if t.initiallySelected == true then KrolBoot.radioSelect(u, r) end
    ui.overlays(r)
    return u
end
ui.holderHooks.RadioButton = function(u, r, hook)
    ui.overlays(r)
    if hook == "leftDown" or hook == "rightDown" then ui.call(u, r, r.OnDown)
    elseif hook == "leftUp" or hook == "rightUp" then KrolBoot.radioSelect(u, r)
    elseif hook == "over" or hook == "leave" or hook == "lose" then ui.call(u, r, r[plainHooks[hook]]) end
end

-- The edit box: `onScreen` required (its width the room for the text); `baseOvl` a child at z -2;
-- `cursor` its pointers; the four font color numbers; its selection's colors (dark gray, 0xff3f3f3f, by default) and
-- the caret's (white). Its text is shown by the original's two forms, `<f..><c..>` with the font and the color number,
-- the selection in the selected color over a box of the selection color, and the caret, while it has the key focus, on
-- for 1/1.5 of a second and off as long, round and round, from every change of the caret (a stepper of two frames at
-- 1.5 a second, stepped only while the box has the key focus and begun again past its last, the caret on its first);
-- the caret and the selection's box over the box's whole height (the output text's place). Keys while enabled (games 28
-- to 32 also visible): Backspace and Delete take out the selection or a character;
-- Left, Right, Home and End move the caret, with Shift setting the anchor where the caret was if there is none and
-- keeping the selection (dropped when the anchor meets the caret), without it dropping the selection; Enter calls
-- OnEditComplete; held under the pointer these are swallowed. Characters, to the one with the key focus (each taken by
-- it, used or not: `ui.keyWalk`), acted on only while not held: Ctrl+X, C, V, A (cut, copy, paste, all), Tab
-- (OnTabPressed, with Shift OnShiftTabPressed), and a letter, figure, mark or space put in for the selection: too wide
-- for the box, not put in and OnTooWide; else OnEdit. A press places the caret at the nearest character (OnClicked);
-- dragging selects. SelectAll, EndSelection; setting enteredString puts the caret at its end and calls OnEdit. Its
-- output text is a Text record of its own under it, given the rectangle (left, top, left, bottom): no width, so it
-- never wraps and lies left; the selection's box a record of its own at z -1 (`ui.editShown`); the box itself draws
-- only the caret. The letters' places are the bitmap faces' (`KrolBoot.textPlaced`), cut to whole numbers.
function AR:EditBox(t)
    if type(t) ~= "table" then programError("ar-fields", "table_expected", 3) end
    if t.onScreen == nil then programError("editbox", "no_on_screen", 3) end
    local u = inner.make("EditBox", t)
    local r = krol.backing(u)
    r.enteredString = tostring(t.enteredString or "")
    if r.caretColor == nil then r.caretColor = Color:New(255, 255, 255, 255) end
    if r.selectionBgColor == nil then r.selectionBgColor = Color:New(255, 63, 63, 63) end
    if r.disabledSelectionBgColor == nil then r.disabledSelectionBgColor = Color:New(255, 63, 63, 63) end
    r.startCursor, r.downCursor = t.cursor, t.cursor
    r.mouseOver, r.down = false, false
    r.krolCaret, r.krolAnchor, r.krolBlink = #r.enteredString, -1, 0
    if t.baseOvl ~= nil then ui.child(u, t.baseOvl, -2, true) end
    -- (Its output text, a Text record of its own beneath it at z 0, at onScreen's top left with no width; its words set
    -- to the original's form at each frame, `ui.editShown`; the selection's box at z -1.)
    local o = r.onScreen
    if type(o) == "userdata" then
        r.krolOutput = inner.make("Text", { onScreen = Rect:New(o.left, o.top, o.left, o.bottom), text = "", useAutotext = false })
        ui.child(u, r.krolOutput, 0, false)
        r.krolSelection = inner.make("FilledBox", {})
        ui.child(u, r.krolSelection, -1, false)
    end
    return u
end
-- A rectangle filled in one color through the record's transform, the color as it is (an internal record: the edit
-- box's selection). `area` the rectangle, `color` the color; nothing while either is missing.
inner.draw.FilledBox = function(r)
    local o, c = r.area, r.color
    if type(o) ~= "userdata" or type(c) ~= "userdata" then return end
    local m = isMatrix(r.transform) and r.transform or Matrix.identity
    local function at(x, y) return Point:New(x * m.a + y * m.c + m.tx, x * m.b + y * m.d + m.ty) end
    if m.b == 0 and m.c == 0 then
        local p, q = at(o.left, o.top), at(o.right, o.bottom)
        krol.fill(math.min(p.x, q.x), math.min(p.y, q.y), math.max(p.x, q.x), math.max(p.y, q.y), c.r or 0, c.g or 0, c.b or 0, c.a or 255)
        return
    end
    local lt, rt, lb, rb = at(o.left, o.top), at(o.right, o.top), at(o.left, o.bottom), at(o.right, o.bottom)
    Draw:Tri(lt, rt, lb, c)
    Draw:Tri(rt, rb, lb, c)
end
function ui.editSelection(r)
    local a, c = r.krolAnchor or -1, r.krolCaret or 0
    if a < 0 or a == c then return nil end
    return math.min(a, c), math.max(a, c)
end
-- (Every change of the caret restarts its showing.)
function ui.caretTo(r, at)
    r.krolCaret, r.krolBlink = at, 0
end
function ui.editPut(r, text, caret)
    r.enteredString, r.krolAnchor = text, -1
    ui.caretTo(r, caret)
end
-- (The places of a text's letters in the output, `xs[i]` before the i-th byte from 0 and `xs[#text]` the laid-out right
-- edge (the rectangle's left for no text): the original's form laid in the bitmap faces at (left, top, left, bottom),
-- each letter's place cut to a whole number. Without the faces, the prelude's stand-in widths.)
function ui.editPlaces(r, text)
    local o = r.onScreen
    local left = type(o) == "userdata" and o.left or 0
    local xs = {}
    if next(KrolBoot.bitmapFonts) == nil then
        for i = 0, #text do xs[i] = left + inner.textWidth(string.sub(text, 1, i), tonumber(r.fontIdx)) end
        return xs
    end
    local form = krol.program_text("editbox", "shown")
    local plain = tonumber(r.enabled ~= false and r.unselectedColor or r.disabledUnselectedColor) or 0
    local shown = form ~= "" and string.format(form, tonumber(r.fontIdx) or 0, plain, text) or text
    local laid = KrolBoot.textLaid(shown)
    local _, bounds = KrolBoot.textPlaced(laid, Rect:New(left, o.top, left, o.bottom))
    local first = #laid.letters - #text
    xs[0] = left
    for i = 0, #text - 1 do
        local l = laid.letters[first + i + 1]
        local x = l and l.x
        xs[i] = x and (x >= 0 and math.floor(x) or math.ceil(x)) or xs[i - 1] or left
    end
    xs[#text] = #text > 0 and bounds.right or left
    return xs
end
function ui.editWidth(r, s)
    local o = r.onScreen
    return ui.editPlaces(r, s)[#s] - (type(o) == "userdata" and o.left or 0)
end
function ui.editNearest(r, px)
    local text = tostring(r.enteredString or "")
    local xs = ui.editPlaces(r, text)
    local best, at = nil, 0
    for i = 0, #text do
        local d = math.abs(xs[i] - (px or 0))
        if best == nil or d < best then best, at = d, i end
    end
    return at
end
function ui.selectAll(r)
    local n = #tostring(r.enteredString or "")
    if n > 0 then
        r.krolAnchor = 0
        ui.caretTo(r, n)
    end
end
function Methods:SelectAll()
    local r = krol.backing(self)
    if r.kind == "EditBox" then ui.selectAll(r) end
end
function Methods:EndSelection()
    local r = krol.backing(self)
    if r.kind == "EditBox" then r.krolAnchor = -1 end
end
function ui.setEntered(u, r, v)
    local text = tostring(v or "")
    ui.editPut(r, text, #text)
    ui.call(u, r, r.OnEdit)
end
function ui.editHook(u, r, hook)
    if hook ~= "leftDown" then return end
    local at = ui.editNearest(r, r.krolPressX)
    r.krolAnchor, r.krolDragFrom = -1, at
    ui.caretTo(r, at)
    ui.call(u, r, r.OnClicked)
end
function ui.editDrag(u, r, px)
    local at = ui.editNearest(r, px)
    if at ~= r.krolCaret then ui.caretTo(r, at) end
    r.krolAnchor = (r.krolDragFrom ~= nil and r.krolDragFrom ~= at) and r.krolDragFrom or -1
end
local editingKeys = { [8] = true, [46] = true, [37] = true, [39] = true, [36] = true, [35] = true, [13] = true }
function ui.editKey(u, r, n)
    if not editingKeys[n] then return false end
    if r.down then return true end
    local text, c = tostring(r.enteredString or ""), r.krolCaret or 0
    local lo, hi = ui.editSelection(r)
    if n == 8 or n == 46 then
        if lo then ui.editPut(r, string.sub(text, 1, lo) .. string.sub(text, hi + 1), lo)
        elseif n == 8 and c > 0 then ui.editPut(r, string.sub(text, 1, c - 1) .. string.sub(text, c + 1), c - 1)
        elseif n == 46 and c < #text then ui.editPut(r, string.sub(text, 1, c) .. string.sub(text, c + 2), c) end
    elseif n == 37 or n == 39 or n == 36 or n == 35 then
        local shift = krol.keyState.held[16]
        if shift and (r.krolAnchor or -1) < 0 then r.krolAnchor = c end
        local to = n == 36 and 0 or n == 35 and #text or math.max(0, math.min(#text, c + (n == 37 and -1 or 1)))
        ui.caretTo(r, to)
        if not shift or r.krolAnchor == to then r.krolAnchor = -1 end
    else
        ui.call(u, r, r.OnEditComplete)
    end
    return true
end
function ui.editChar(u, r, ch)
    if r.down then return false end
    local b = string.byte(ch)
    local text, c = tostring(r.enteredString or ""), r.krolCaret or 0
    local lo, hi = ui.editSelection(r)
    if b == 24 or b == 3 then
        if lo then
            krol.clipboard_copy(string.sub(text, lo + 1, hi))
            if b == 24 then ui.editPut(r, string.sub(text, 1, lo) .. string.sub(text, hi + 1), lo) end
        end
        return true
    end
    if b == 1 then
        ui.selectAll(r)
        return true
    end
    if b == 9 then
        if krol.keyState.held[16] then ui.call(u, r, r.OnShiftTabPressed) else ui.call(u, r, r.OnTabPressed) end
        return true
    end
    local add = ch
    if b == 22 then
        add = krol.clipboard() or ""
    elseif not (string.find(ch, "^%w$") or string.find(ch, "^%p$") or ch == " ") then
        return false
    end
    local from, to = lo or c, hi or c
    local new = string.sub(text, 1, from) .. add .. string.sub(text, to + 1)
    local o = r.onScreen
    if type(o) == "userdata" and ui.editWidth(r, new) > o.right - o.left then
        ui.call(u, r, r.OnTooWide)
        return false
    end
    ui.editPut(r, new, from + #add)
    ui.call(u, r, r.OnEdit)
    return true
end
-- (The output text's words: the original's form with the font and color numbers, the selected form while a selection
-- stands.)
function ui.editShown(r)
    local out = r.krolOutput and krol.backing(r.krolOutput)
    if out == nil then return end
    local text = tostring(r.enteredString or "")
    local on = r.enabled ~= false
    local font = tonumber(r.fontIdx) or 0
    local plain = tonumber(on and r.unselectedColor or r.disabledUnselectedColor) or 0
    local picked = tonumber(on and r.selectedColor or r.disabledSelectedColor) or 0
    local lo, hi = ui.editSelection(r)
    local shown = text
    local form = krol.program_text("editbox", lo and "shown_selected" or "shown")
    if form ~= "" and lo then
        shown = string.format(form, font, plain, string.sub(text, 1, lo), picked, string.sub(text, lo + 1, hi), plain, string.sub(text, hi + 1))
    elseif form ~= "" then
        shown = string.format(form, font, plain, text)
    end
    out.text = shown
    -- (The selection's box, its own record at z -1: only while a selection stands, from the place of its first letter
    -- to that after its last, over the box's height; selectionBgColor while the box is enabled and visible, else
    -- disabledSelectionBgColor.)
    local box = r.krolSelection and krol.backing(r.krolSelection)
    if box then
        local o = r.onScreen
        if lo and type(o) == "userdata" then
            local xs = ui.editPlaces(r, text)
            box.area = Rect:New(xs[lo], o.top, xs[hi], o.bottom)
            box.color = (r.enabled ~= false and r.visible ~= false) and r.selectionBgColor or r.disabledSelectionBgColor
        else
            box.area = nil
        end
    end
end
-- (The box itself draws only the caret.)
inner.draw.EditBox = function(r, u)
    local o = r.onScreen
    if type(o) ~= "userdata" then return end
    local text = tostring(r.enteredString or "")
    if ui.keys.focus == r.uniqueAlias and (r.krolBlink or 0) % (2 / 1.5) < 1 / 1.5 and type(r.caretColor) == "userdata" then
        local x = ui.editPlaces(r, text)[math.max(0, math.min(#text, r.krolCaret or 0))]
        Methods.DrawLine(u, Point:New(x, o.top), Point:New(x, o.bottom), r.caretColor)
    end
end
-- The slider: `hs` and `knobOvl` required, `baseOvl` giving the knob's area (its onScreen, over a knobArea given), one
-- or the other needed; the three become its children, baseOvl at z -1. The knob's size is its picture's; one larger
-- than the area is the original's error line (`KrolBoot.errorLine`); knobMax is the room left. knobPos is held to
-- 0..knobMax (from game 30 snapped to knobStep, halves away from zero), the knob placed by it and OnKnobMoved called
-- when it changes. percent is knobPos over knobMax (0 where that is 0 over 0). Each frame the knob takes baseColor
-- while enabled, else disabledColor; while its hotspot is held down the knob's middle follows the pointer; the wheel
-- moves it by scrollAmount a notch over scrollArea or the hotspot: a notch turned away from the player moves it toward
-- 0.
local function roundAway(v) return KrolBoot.roundHalfAway(v) end
percentOf = function(r)
    local p, m = r.knobPos, r.knobMax
    if type(p) ~= "userdata" or type(m) ~= "userdata" then return Point:New(0, 0) end
    local x, y = p.x / m.x, p.y / m.y
    if x ~= x then x = 0 end
    if y ~= y then y = 0 end
    return Point:New(x, y)
end
setKnob = function(u, r, v)
    local m = r.knobMax
    if type(v) ~= "userdata" and type(v) ~= "table" or type(m) ~= "userdata" then return end
    local x = math.max(0, math.min(m.x, tonumber(v.x) or 0))
    local y = math.max(0, math.min(m.y, tonumber(v.y) or 0))
    if krol.feature.sliderKnobStep then
        local s = r.knobStep
        local sx, sy = type(s) == "userdata" and s.x or 1, type(s) == "userdata" and s.y or 1
        if sx ~= 0 then x = roundAway(x / sx) * sx end
        if sy ~= 0 then y = roundAway(y / sy) * sy end
    end
    local was = r.knobPos
    if type(was) == "userdata" and was.x == x and was.y == y then return end
    r.knobPos = Point:New(x, y)
    local home, knob = r.knobHome, r.knobOvl and krol.backing(r.knobOvl)
    if knob and home then
        knob.onScreen = Rect:New(home.left + roundAway(x), home.top + roundAway(y), home.right + roundAway(x), home.bottom + roundAway(y))
    end
    if type(r.OnKnobMoved) == "function" then r.OnKnobMoved(u) end
end
function AR:Slider(t)
    if type(t) ~= "table" then programError("ar-fields", "table_expected", 3) end
    if t.hs == nil then programError("slider", "no_hs", 3) end
    if t.knobOvl == nil then programError("slider", "no_knob", 3) end
    local area = t.baseOvl ~= nil and krol.backing(t.baseOvl).onScreen or t.knobArea
    if type(area) ~= "userdata" or area.right <= area.left or area.bottom <= area.top then programError("slider", "no_area", 3) end
    local given = t.knobPos
    local config = {}
    for k, v in pairs(t) do if k ~= "knobPos" then config[k] = v end end
    local u = inner.make("Slider", config)
    local r = krol.backing(u)
    r.knobArea = Rect:New(area.left, area.top, area.right, area.bottom)
    if krol.feature.sliderKnobStep and r.knobStep == nil then r.knobStep = Point:New(1, 1) end
    for _, name in ipairs({ "hs", "knobOvl", "baseOvl" }) do
        if t[name] ~= nil then
            Methods.Attach(u, t[name])
            krol.backing(t[name]).krolSlave = true
        end
    end
    owned(t.hs, u)
    if t.baseOvl ~= nil then
        local br = krol.backing(t.baseOvl)
        br.z, br.keyZ = -1, -1
    end
    -- (InitRange.)
    local src = krol.backing(t.knobOvl).source
    local w = type(src) == "userdata" and (src.right - src.left) or 0
    local h = type(src) == "userdata" and (src.bottom - src.top) or 0
    local aw, ah = area.right - area.left, area.bottom - area.top
    if w > aw or h > ah then
        -- (The original's error line under its caption: the original ends at the next frame.)
        errorLine(word("slider", "init_range_where", "the slider"),
                  string.format(word("slider", "knob_fit", standIns.knob_fit), tostring(src), tostring(area)))
    end
    r.knobHome = Rect:New(area.left, area.top, area.left + w, area.top + h)
    r.knobMax = Point:New(aw - w, ah - h)
    r.knobPos = Point:New(0, 0)
    krol.backing(t.knobOvl).onScreen = Rect:New(area.left, area.top, area.left + w, area.top + h)
    if given ~= nil then setKnob(u, r, given) end
    return u
end
local function sliderFrame(u, r)
    local knob = r.knobOvl and krol.backing(r.knobOvl)
    local color = r.enabled ~= false and r.baseColor or r.disabledColor
    if knob and type(color) == "userdata" then knob.modColor = color end
    local hs = r.hs and krol.backing(r.hs)
    local x, y = inner.scenePointer()
    local m = isMatrix(r.invTransform) and r.invTransform or Matrix.identity
    local px, py = x * m.a + y * m.c + m.tx, x * m.b + y * m.d + m.ty
    local home = r.knobHome
    if hs and hs.down and home then
        setKnob(u, r, Point:New(px - (home.left + home.right) / 2, py - (home.top + home.bottom) / 2))
    end
    local n = -(krol.wheel() or 0)
    if n ~= 0 and r.enabled ~= false and type(r.scrollAmount) == "userdata" and type(r.knobPos) == "userdata" then
        local inside = pointerIn(r, r.scrollArea, x, y) or (hs and hs.mouseOver)
        if inside then setKnob(u, r, Point:New(r.knobPos.x + r.scrollAmount.x * n, r.knobPos.y + r.scrollAmount.y * n)) end
    end
end

