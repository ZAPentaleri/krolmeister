-- Part of the Krolmeister Project (2019-2026).
-- The hotspot. Its first fields: watchLeft yes, watchRight no, no tooltip, the original's own tooltip manager, its four
-- pointers (a `cursor` given is the start and down ones, the drag ones cleared; a pointer that does not exist logged),
-- mouseOver and down no; from game 30 tileSize (0, 0) and cursorTile (-99999, -99999), from game 31 allowSlide no and
-- slideDistance 5 (as each game sets them: game 29 has neither, game 30 no slide).
local noTile = -99999
local hotspotCursors = { "startCursor", "downCursor", "dragOnCursor", "dragOffCursor" }
-- (A pointer named that does not exist is logged at each setting, the log's first blank the original's name of the
-- pointer's state: over and not held, held and over, a drag over it, held and not over.
-- Which name goes with which field, in games 26 and 32 (the hotspot's making hands startCursor,
-- downCursor, dragOnCursor and dragOffCursor to the four setters, each warning with its own state's name, in that
-- order: over and not held, held and over, a drag over it, held and not over).)
local cursorStates = { startCursor = "state_start", downCursor = "state_down", dragOnCursor = "state_drag_on",
                       dragOffCursor = "state_drag_off" }
function ui.cursorNamed(which, name, r)
    if type(name) == "string" and name ~= "" and Cursor[name] == nil then
        -- (The original's warning line, captioned with the hotspot's path.)
        KrolBoot.warnLine(r and KrolBoot.recordPath(r) or "", string.format(word("hotspot", "cursor_missing", "%s pointer %s does not exist"),
                                              word("hotspot", cursorStates[which] or "", which), name))
    end
end
function ui.setCursor(r, v)
    r.cursor, r.startCursor, r.downCursor, r.dragOnCursor, r.dragOffCursor = v, v, v, nil, nil
    ui.cursorNamed(hotspotCursors[1], v, r)
    ui.cursorNamed(hotspotCursors[2], v, r)
end
do
    local rawNav = AR.NavLogic
    AR.NavLogic = function(self, t)
        local u = rawNav(self, t)
        local r = krol.backing(u)
        if r.watchLeft == nil then r.watchLeft = true end
        if r.watchRight == nil then r.watchRight = false end
        if r.tooltip == nil then r.tooltip = "" end
        if r.tooltipManager == nil then r.tooltipManager = krol.program_text("hotspot", "tooltip_manager") end
        if r.cursor ~= nil then
            ui.setCursor(r, r.cursor)
        else
            for _, f in ipairs(hotspotCursors) do ui.cursorNamed(f, r[f], r) end
        end
        r.mouseOver, r.down = false, false
        if krol.feature.hotspotCursorTile then
            if r.tileSize == nil then r.tileSize = Point:New(0, 0) end
            r.cursorTile = Point:New(noTile, noTile)
        end
        if krol.feature.hotspotSlide then
            if r.allowSlide == nil then r.allowSlide = false end
            if r.slideDistance == nil then r.slideDistance = 5 end
        end
        return u
    end
    AR.Hotspot = AR.NavLogic
end
-- Its going, after its own OnLeftUp or OnRightUp (game 32 also OnKeyUp; `KrolBoot.placeDone`, which asks for its scene
-- first): done, and Done: not enabled, not visible, paused, and its OnDone. `Reset` makes it active again (done no
-- longer); `ResetInactive` leaves it not done but inactive. Each by the set-active step.
function KrolBoot.recordDone(u, r)
    setActive(r, false)
    r.done = true
    ui.call(u, r, r.OnDone)
end
-- (A record's script called as `ui.call` calls it, for the kinds' work in the prelude (src/lua/prelude/).)
function KrolBoot.callRecordScript(u, r, f, ...) return ui.call(u, r, f, ...) end
-- Every kind alike, as in game 26: each kind's reset clears its own marks, then the base reset makes the record active
-- (or, for ResetInactive, inactive) by the set-active step and tells OnReset; Restart is the set-active step and then
-- the kind's reset. Reset and ResetInactive leave a kept `active` function, which is asked again at the next frame.
-- Restart in games 26 to 31 drops it (the step used there clears the function's mark after the three local fields, in
-- 26 and 31), so the record restarted stays on until a script sets `active` again; game 32's step keeps it. (So a
-- record made with `active = false` and restarted by a script runs: game 26's title, its Initialize restarted by the
-- click.)
do
    local rawReset, rawRestart, rawDone = Methods.Reset, Methods.Restart, Methods.Done
    -- (A record's Done: the set-active step's reverse, then done and its OnDone.)
    function Methods:Done(...)
        setActive(krol.backing(self), false)
        return rawDone(self, ...)
    end
    local function reset(self, on, ...)
        local r = krol.backing(self)
        local test = r.test
        if r.kind == "NavLogic" then r.went = nil end
        setActive(r, on)
        local out = rawReset(self, ...)
        r.test = test
        refresh(r)
        return out
    end
    function Methods:Reset(...) return reset(self, true, ...) end
    function Methods:ResetInactive(...) return reset(self, false, ...) end
    function Methods:Restart(...)
        local r = krol.backing(self)
        local test = r.test
        local out = rawRestart(self, ...)
        if krol.feature.restartKeepsTest then r.test = test end
        return out
    end
end
-- Its own events, told to its scripts, or to the button, check box or radio button holding it (`ui.holderHooks`); an
-- edit box's own hotspot to the edit box. A plain hotspot goes after its OnLeftUp and OnRightUp (game 32: and OnKeyUp).
-- Game 32's key events: only a button takes its hotspot's key down and up; the key focus lost is
-- always the hotspot's own.
local plainHooks = { over = "OnMouseOver", leave = "OnMouseLeave", lose = "OnLoseMouseFocus", leftDown = "OnLeftDown",
                     rightDown = "OnRightDown", leftUp = "OnLeftUp", rightUp = "OnRightUp", dragEnter = "OnDragEnter",
                     dragLeave = "OnDragLeave", dragDrop = "OnDragDrop", keyDown = "OnKeyDown", keyUp = "OnKeyUp",
                     loseKey = "OnLoseKeyFocus" }
local keyHooks = { keyDown = true, keyUp = true, loseKey = true }
ui.holderHooks = {}
function ui.hook(u, r, hook, source)
    -- (A node's turning hotspot: its own work, and it never goes; see `KrolBoot.makeTurnSpots`.)
    if r.krolTurn ~= nil then
        local f = r[plainHooks[hook]]
        if type(f) == "function" then f() end
        return
    end
    local holder = r.krolHolder
    if holder ~= nil then
        local hr = krol.backing(holder)
        if not keyHooks[hook] or (hr and hr.kind == "Button" and hook ~= "loseKey") then
            local f = hr and ui.holderHooks[hr.kind]
            if f then f(holder, hr, hook)
            elseif hr then krol.fallback("lua.hotspot.holder_no_hooks", tostring(hr.kind) .. " " .. tostring(hook)) end
            return
        end
    end
    if r.kind == "EditBox" then return ui.editHook(u, r, hook) end
    local name = plainHooks[hook]
    if source ~= nil then ui.call(u, r, r[name], source) else ui.call(u, r, r[name]) end
    if hook == "leftUp" or hook == "rightUp" or hook == "keyUp" then KrolBoot.placeDone(u, r) end
end
-- (The tooltip: `Show` (with the text, the place and the record's transform) and `Hide` sent to the tooltip manager,
-- when both it and the text are given; their names are the original's.)
function ui.tooltip(r, which)
    local tip, manager = r.tooltip, r.tooltipManager
    if type(tip) ~= "string" or tip == "" or type(manager) ~= "string" or manager == "" then return end
    local action = krol.program_text("hotspot", which)
    if action == "" then return end
    if which == "show" then Hub.deliver(r.uniqueAlias, manager, action, tip, r.onScreen, r.transform)
    else Hub.deliver(r.uniqueAlias, manager, action) end
end
-- The hub's messages to a hotspot: focus gained or lost (its OnLoseMouseFocus only when the pointer is not over it),
-- the pointer over or gone (the tooltip shown or hidden), a drag come over, gone or dropped (with the record dragged).
function ui.message(u, what, source)
    local r = krol.backing(u)
    if r == nil or (r.kind ~= "NavLogic" and r.kind ~= "EditBox") then return end
    if what == "gain" then
        r.down = true
    elseif what == "lose" then
        r.down = false
        if not r.mouseOver then ui.hook(u, r, "lose") end
    elseif what == "over" then
        r.mouseOver = true
        ui.tooltip(r, "show")
        ui.hook(u, r, "over")
    elseif what == "leave" then
        r.mouseOver = false
        ui.tooltip(r, "hide")
        ui.hook(u, r, "leave")
    else
        r.krolDragOver = what == "dragEnter"
        ui.hook(u, r, what, source)
    end
end
-- Whether the point is on it: inside its place, carried into its own figures by its inverse transform; with a `ref`
-- picture, where that picture is not see-through there, or just `refColor` (the prelude's shape test); a `source` not
-- the place's size is the original's error line at a pointer move and never hit.
-- (The size line is written by the move's handler, at a pointer move: `moving`.)
-- (Game 32 carries the point by its scale-turn-move inverse, `KrolBoot.srtCarry`; a `ref` picture's point is
-- the carried point rounded half away from zero, the place tested on the unrounded one.)
function ui.hit(r, x, y, moving)
    local m = isMatrix(r.invTransform) and r.invTransform or Matrix.identity
    local px, py
    if krol.feature.pointerSrtCarry then
        px, py = KrolBoot.srtCarry(m, x, y, true)
    else
        px, py = x * m.a + y * m.c + m.tx, x * m.b + y * m.d + m.ty
    end
    local o, s = r.onScreen, r.source
    if type(o) ~= "userdata" then return false, px, py end
    if type(r.ref) == "string" and r.ref ~= "" then
        if type(s) == "userdata" and s.right > s.left and (s.right - s.left ~= o.right - o.left or s.bottom - s.top ~= o.bottom - o.top) then
            if moving then
                -- (The original's error line: the original ends at the next frame.)
                errorLine(word("hotspot", "ref_size_where", ""), string.format(word("hotspot", "ref_size", "a place's source %s and place %s differ in size"), tostring(s), tostring(o)))
            end
            return false, px, py
        end
        return inner.onPlace(r, px, py, KrolBoot.roundHalfAway(px, true), KrolBoot.roundHalfAway(py, true)), px, py
    end
    return px >= o.left and px < o.right and py >= o.top and py < o.bottom, px, py
end
-- (Games 30 to 32: the tile under the pointer, counted from 1, while the pointer is on it or it is held; else -99999.
-- Its change calls the record's own function of the original's name.)
function ui.tile(u, r, hit, px, py)
    local ts, o = r.tileSize, r.onScreen
    local tx, ty = noTile, noTile
    if (hit or r.down) and type(ts) == "userdata" and ts.x > 0 and ts.y > 0 and type(o) == "userdata" then
        tx, ty = math.floor((px - o.left) / ts.x) + 1, math.floor((py - o.top) / ts.y) + 1
    end
    local was = r.cursorTile
    if type(was) == "userdata" and was.x == tx and was.y == ty then return end
    r.cursorTile = Point:New(tx, ty)
    local name = krol.program_text("hotspot", "tile_changed")
    if name ~= "" then ui.call(u, r, r[name]) end
end
-- The handlers of the scene's pointer passes, each answering whether it takes the event (every one needs the record
-- enabled). The move: on it; while held, an edit box's selection follows; from game 31, held and moved slideDistance
-- from the press with allowSlide, it no longer takes the pointer until let go. A sink takes all inside it.
-- An Override in the same lists: each of its handlers works only while it is not done and is enabled and visible, calls
-- its script with the record alone (the wheel's with the turn too) and takes the event when the script answers yes.
function ui.overrideLive(r) return not r.done and r.enabled ~= false and r.visible ~= false end
function ui.overrideAsk(e, name, ...)
    local r = e.r
    if not ui.overrideLive(r) or type(r[name]) ~= "function" then return false end
    return ui.call(e.u, r, r[name], ...) and true or false
end
local overrideButtons = { leftDown = "OnLeftDown", leftUp = "OnLeftUp", rightDown = "OnRightDown", rightUp = "OnRightUp" }
function ui.move(e, x, y)
    local u, r = e.u, e.r
    if ui.clipped(e) then return false end
    if r.kind == "Override" then return ui.overrideAsk(e, "OnMouseMove") end
    if r.kind == "Sink" then return KrolBoot.sinkTakes(r, x, y) end
    if r.enabled == false then return false end
    local hit, px, py = ui.hit(r, x, y, true)
    if r.down and r.kind == "EditBox" then ui.editDrag(u, r, px) end
    if krol.feature.hotspotSlide and r.kind == "NavLogic" then
        if r.down and r.allowSlide == true and r.krolPress and not r.krolSlid then
            local dx, dy = x - r.krolPress.x, y - r.krolPress.y
            if math.sqrt(dx * dx + dy * dy) >= (tonumber(r.slideDistance) or 0) then r.krolSlid = true end
        end
        if r.down and r.krolSlid then hit = false end
    end
    if krol.feature.hotspotCursorTile and r.kind == "NavLogic" then ui.tile(u, r, hit, px, py) end
    return hit
end
function ui.focusedAsk(e)
    local r = e.r
    return not ui.clipped(e) and (r.kind == "NavLogic" or r.kind == "EditBox") and r.enabled ~= false and r.down == true
end
-- A button going down: watched (left by watchLeft, right by watchRight) and the pointer over it: its OnLeftDown or
-- OnRightDown. Coming up: watched and it held: its OnLeftUp or OnRightUp only if the pointer is over it, taken either
-- way.
function ui.button(e, pass, x, y)
    local u, r = e.u, e.r
    if (pass == "leftDown" or pass == "rightDown") and ui.clipped(e) then return false end
    if r.kind == "Override" then return ui.overrideAsk(e, overrideButtons[pass]) end
    if r.kind == "Sink" then return KrolBoot.sinkTakes(r, x, y) end
    if r.enabled == false then return false end
    local left = pass == "leftDown" or pass == "leftUp"
    if (left and r.watchLeft == false) or (not left and r.watchRight ~= true) then return false end
    if pass == "leftDown" or pass == "rightDown" then
        if not r.mouseOver then return false end
        local _, px = ui.hit(r, x, y)
        r.krolPress, r.krolSlid, r.krolPressX = Point:New(x, y), false, px
        ui.hook(u, r, pass)
        return true
    end
    if not r.down then return false end
    if r.mouseOver then ui.hook(u, r, pass) end
    return true
end

