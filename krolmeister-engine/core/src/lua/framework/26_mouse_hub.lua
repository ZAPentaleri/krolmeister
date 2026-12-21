-- Part of the Krolmeister Project (2019-2026).
-- ── the mouse hub ─────────────────────────────────────────────────────────────────────────────────────────
-- The scene's records that hear the pointer (hotspots, edit boxes and sinks), walked by the tree from the nearest (the
-- stream's share, then each level by z, of equal z the later made first, a child at its parent's place), each pass
-- stopping at the first that takes it. The hub keeps the name of the record the pointer is over and of the one focused.
-- A move: the first taker is over; when that changes, the old one is told the pointer left (and, while one is focused,
-- the drag left), the new one that it is over (and the drag came); then the focused one is asked whether it is enabled,
-- and if not the drag leaves and the focus is dropped.
-- A button going down, only while nothing is focused: the taker is focused (the old told it lost the focus, the new
-- that it gained it), unless it is an Override, which takes the press and no focus. A button coming up taken: the focus is dropped and, if the pointer moved onto another while
-- focused, the one now under it is told the focused one was dropped on it. Every hotspot, edit box and sink of a
-- running stream's scene is in the lists from its making until it dies, in the order made, each handler testing only
-- that it is enabled (hidden, paused or inactive it still takes the pointer; gone, Done or ResetInactive leave it not
-- enabled); a record gone counts as none; the focus dropped by an answer of not enabled is told as lost.
-- Every Override is in the lists too, and the wheel's pass is theirs alone; a record of a disabled stream is not
-- enabled. The window losing the pointer, the original's MouseLeave, as the platform tells it (see ui.pointerTick). The
-- wheel: one OnMouseScroll per wheel message in the order they came (a message under a notch told 0), each in whole
-- notches, a turn away from the player below zero, each message's remainder carried to the next (krol.wheel_messages).
KrolBoot.handlerListKinds = { NavLogic = true, Sink = true, EditBox = true, Button = true, CheckBox = true, RadioButton = true,
                        Slider = true, Override = true }
local listens = { NavLogic = true, Sink = true, EditBox = true, Override = true }
ui.mouse = { over = nil, focused = nil, moved = false }
function ui.named(name)
    if name == nil then return nil end
    local h = holderOf(name)
    return h and h.u or nil
end
function ui.list()
    local list = {}
    for k = 1, #streams do
        local st = streams[k]
        if not (st.paused or st.held or st.ended) then
            for i = 1, #st.records do
                local u = st.records[i]
                local r = krol.backing(u)
                if listens[r.kind] then
                    list[#list + 1] = { u = u, r = r, z = KrolBoot.ownDepth(r) + KrolBoot.streamShare(k), made = r.madeOrder or 0,
                                        path = KrolBoot.drawOrderKey(r, KrolBoot.streamShare(k)), clips = clipsAbove(r) }
                end
            end
        end
    end
    -- (By the tree, from the nearest: see `KrolBoot.treeOrder`.)
    table.sort(list, function(a, b) return KrolBoot.farther(b.path, a.path) end)
    return list
end
function ui.first(list, f, ...)
    for _, e in ipairs(list) do
        if f(e, ...) then return e end
    end
    return nil
end
function ui.setFocus(name)
    local m = ui.mouse
    if name == m.focused then return end
    local old = ui.named(m.focused)
    m.focused = name
    if old then ui.message(old, "lose") end
    local new = ui.named(name)
    if new then ui.message(new, "gain") end
end
function ui.pointerStep(x, y, moved, pressed, released, rightPressed, rightReleased, wheel)
    local m = ui.mouse
    local list = ui.list()
    local focused = ui.named(m.focused)
    if focused == nil then m.focused = nil end
    if moved then
        ui.clipMove(list, x, y)
        local e = ui.first(list, ui.move, x, y)
        local name = e and e.r.uniqueAlias or nil
        if name ~= m.over then
            if focused then m.moved = true end
            local old = ui.named(m.over)
            if old then
                ui.message(old, "leave")
                if focused then ui.message(old, "dragLeave", focused) end
            end
            if e then
                ui.message(e.u, "over")
                if focused then ui.message(e.u, "dragEnter", focused) end
            end
            m.over = name
        end
        if focused and krol.backing(focused).enabled == false then
            local over = ui.named(m.over)
            if over then ui.message(over, "dragLeave", focused) end
            ui.setFocus(nil)
        end
        -- (The focused pass, next in the original's input step while the window has the pointer (games 26
        -- and 32): the first enabled hotspot holding the focus (an edit box's by its click hotspot), in the
        -- passes' order and under clips only while the last move tested inside them, answers; one answering that is not
        -- the record the hub has focused clears the hub's focus.)
        local held = ui.first(list, ui.focusedAsk)
        if held and held.r.uniqueAlias ~= m.focused then ui.setFocus(nil) end
    end
    -- (As in game 26: the window's double-click message is taken as a press that marks itself double;
    -- while the hub tells that press, the scripts' `Cursor.leftDouble` (or `rightDouble`) is true, and false again
    -- after. The engine knows a double click by Windows' rule: `KrolBoot.doubleClick`.)
    local doubles = { leftDown = pressed and KrolBoot.doubleClick("left", x, y), rightDown = rightPressed and KrolBoot.doubleClick("right", x, y) }
    for _, b in ipairs({ { pressed, "leftDown" }, { rightPressed, "rightDown" } }) do
        if b[1] then
            KrolBoot.leftDouble, KrolBoot.rightDouble = b[2] == "leftDown" and doubles.leftDown, b[2] == "rightDown" and doubles.rightDown
            if ui.named(m.focused) == nil then
                local e = ui.first(list, ui.button, b[2], x, y)
                if e and e.r.kind ~= "Override" then ui.setFocus(e.r.uniqueAlias) end
            end
            KrolBoot.leftDouble, KrolBoot.rightDouble = false, false
        end
    end
    for _, b in ipairs({ { released, "leftUp" }, { rightReleased, "rightUp" } }) do
        if b[1] then
            local was = ui.named(m.focused)
            if ui.first(list, ui.button, b[2], x, y) then
                ui.setFocus(nil)
                local over = ui.named(m.over)
                if m.moved and was and over and over ~= was then ui.message(over, "dragDrop", was) end
                m.moved = false
            end
        end
    end
    for _, n in ipairs(wheel or {}) do
        ui.first(list, function(e) return e.r.kind == "Override" and not ui.clipped(e) and ui.overrideAsk(e, "OnMouseScroll", n) end)
    end
end
-- The cursor pass, each frame: the first record with a pointer to show (a hotspot's start pointer while the pointer is
-- over it and it is not held, its drag-on pointer so while a drag is over it, its down pointer while held and over,
-- its drag-off pointer while held and not over; a sink taking the pointer its own); an empty one is passed over. An
-- Override's ChangeCursor(this) answering a text (or a number) takes the pass, that text the pointer's name.
-- A record's pointer is a name or the scripts' `Cursor.Name`: the original's Cursor reader answers a name it holds
-- (found whatever its capitals) with that name, so `cursor = Cursor.Uturn` names the shape "UTurn"; here `Cursor.Name`
-- is the shape itself and stands for its name (`ui.cursorShape`).
function ui.cursorShape(v)
    if type(v) == "table" and v.kind == "cursor" then return v end
    if type(v) == "string" and v ~= "" and type(Cursor[v]) == "table" then return Cursor[v] end
    return nil
end
function KrolBoot.cursorPass(x, y)
    for _, e in ipairs(ui.list()) do
        local r = e.r
        local name = nil
        if ui.clipped(e) then
            name = nil
        elseif r.kind == "Override" then
            if ui.overrideLive(r) and type(r.ChangeCursor) == "function" then
                local a = ui.call(e.u, r, r.ChangeCursor)
                if type(a) == "string" or type(a) == "number" then
                    local c = Cursor[tostring(a)]
                    return type(c) == "table" and c or nil
                end
                if type(a) == "table" and a.kind == "cursor" then return a end
            end
        elseif r.kind == "Sink" then
            if KrolBoot.sinkTakes(r, x, y) then name = r.cursor end
        elseif r.enabled ~= false then
            if r.mouseOver and not r.down then
                if r.krolDragOver then name = r.dragOnCursor else name = r.startCursor end
            elseif r.mouseOver then
                name = r.downCursor
            elseif r.down then
                name = r.dragOffCursor
            end
        end
        local shape = ui.cursorShape(name)
        if shape then return shape end
    end
    return nil
end
-- (Each frame, before the records' work, as the original takes its window's messages first. The move pass runs every
-- frame while the window has the pointer, whether or not it moved (games 26 and 32: the frame's
-- input step asks only that the window has the mouse), so a place made under a still pointer is over at the next
-- frame; the window's leaving stops it until the pointer moves again.)
do
    local lastX, lastY, rightWas, away = nil, nil, false, false
    function ui.pointerTick()
        local x, y, clicked, pressed = inner.scenePointer()
        local rightDown = select(9, krol.pointer()) and true or false
        local rightPressed, rightReleased = rightDown and not rightWas, rightWas and not rightDown
        rightWas = rightDown
        local moved = x ~= lastX or y ~= lastY
        lastX, lastY = x, y
        local wheel = {}
        -- (A message under a notch is told 0, the whole number the original pushes, not a negative zero.)
        for i, n in ipairs(krol.wheel_messages and krol.wheel_messages() or {}) do wheel[i] = n == 0 and 0 or -n end
        -- (The window losing the pointer, first in the input step:
        -- the record over it is told MouseLeave, and over and focus are cleared, no other message told. The
        -- platform tells the leaving: krol.pointer_left.)
        if krol.pointer_left and krol.pointer_left() then
            local m = ui.mouse
            local old = ui.named(m.over)
            if old then ui.message(old, "leave") end
            m.over, m.focused, m.moved = nil, nil, false
            away = true
        elseif moved then
            away = false
        end
        ui.pointerStep(x, y, not away, pressed, clicked, rightPressed, rightReleased, wheel)
    end
end

