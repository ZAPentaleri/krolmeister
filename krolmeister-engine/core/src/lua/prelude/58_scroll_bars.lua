-- Part of the Krolmeister Project (2019-2026).
-- ── scroll bars and the wheel ─────────────────────────────────────────────
-- A scroll bar: an arrow at each end and a handle in the track between. It belongs to the scrolling panels that name
-- it, and shows the one of them with something to scroll. The handle's length is the share of the contents that can be
-- seen; an arrow moves the contents by the panel's step (again and again while held), the track by the bar's page, and
-- the handle is dragged. The bar tells its script where the contents now stand, and the script tells the panels.
-- (Games 22 to 25 and 01R and the first Dossier game as their interfaces do, below; games 20, 21 and D02 have game
-- 22's bar and game 19 the first Dossier game's.)
-- (Games 23, 24, 25 and 01R: their interface's own bar, the same figures with the differences noted below, its drawing
-- while nothing scrolls (see the drawing of a "ScrollBar") and the wheel (`KrolBoot.interfaceWheel`) their own.)
-- (The shared bar (`krol.feature.scrollBarOwnPlace`: games 19 to 22 and the two Dossier games): the bar keeps a place
-- of its own, in pixels, from 0 to its end less its page. Its end is what its panel gives it as the panel lays out: the
-- furthest of the panel's contents, made longer so that it less the panel's height is a whole number of the panel's
-- scrollPixels;
-- its page is its pixelsToScroll. With its end no more than its page the place is 0. Each laying out of the panel and
-- each move tells the bar's script the place; the script hands it to the panel (its "setValue"), which shows its
-- contents from that place made the nearest whole step.)
function KrolBoot.barSpan(w, q)
    local b = q.bg and (q.bg.at or q.bg.c.onScreen)
    local step = math.max(1, math.floor(tonumber(q.config.scrollPixels) or 6))
    local far = math.floor(q.total or 0)
    local over = far - (b and (b.bottom - b.top) or 0)
    if over > 0 and over % step > 0 then far = far + step - over % step end
    return far, math.floor(tonumber(w.c.pixelsToScroll) or 1)
end
-- (The bar's place, kept within its end less its page. In games 19 to 25, 01R and the two Dossier games the panel's
-- scroll moves only by its "setValue", which gives the bar its place when another sender sent it (games 22 to 25 and
-- 01R's inventory scrolls nothing either).)
function KrolBoot.barPlace(w, q)
    local far, page = KrolBoot.barSpan(w, q)
    if q.scrolled ~= q.barShown then
        w.barAt, q.barShown = math.floor(q.scrolled or 0), q.scrolled
    end
    local at = math.floor(w.barAt or 0)
    if at < 0 or far <= page then at = 0 elseif at + page > far then at = far - page end
    w.barAt = at
    return at, far, page
end
-- (The bar's place told to its script, as each change and each laying out of its panel does: while there is something
-- to scroll, and once more as there stops being. A bar told again while it is being told is told again within, as the
-- interfaces' messages are sent at once with no guard: games 19 to 22 and the two Dossier games, and 23, 24, 25 and
-- 01R.)
function KrolBoot.barTell(w, q)
    local at, far, page = KrolBoot.barPlace(w, q)
    local live = far > page
    if not live and not w.barLive then return end
    w.barLive = live
    tell(w, "default", at)
end
-- (A scrolling panel laid out gives the bar it names its end, see above.)
function KrolBoot.barLaid(p)
    if not krol.feature.scrollBarOwnPlace or not p or not p.scrolls then return end
    local w = widgets[string.lower(tostring(p.config.scrollBarName or ""))]
    if w and w.kind == "ScrollBar" then KrolBoot.barTell(w, p) end
end
-- (The wheel over a scrolling panel moves its bar back by scrollPixels a notch turned away from the player.)
function KrolBoot.barWheel(p, notches)
    local w = widgets[string.lower(tostring(p.config.scrollBarName or ""))]
    if not (w and w.kind == "ScrollBar") then return end
    local step = math.max(1, math.floor(tonumber(p.config.scrollPixels) or 6))
    w.barAt = KrolBoot.barPlace(w, p) - notches * step
    KrolBoot.barTell(w, p)
end
local function barPanel(w)
    local name = string.lower(tostring(w.c.name or ""))
    local found = nil
    for i = 1, #panels do
        local q = panels[i]
        if q.scrolls and string.lower(tostring(q.config.scrollBarName or "")) == name then
            if q.visible and (q.most or 0) > 0 then return q end
            found = found or q
        end
    end
    return found
end
local function barParts(w)
    local o = widgetRect(w)
    local q = barPanel(w)
    -- (The shared bar, see `KrolBoot.barSpan`: the handle's length the track's times the page over the end, cut, at
    -- least 8; its top the track's top and the room left times the place over the end less the page, cut toward zero.
    -- Games 20 to 25, 01R and the second Dossier game, as game 22's interface does: the bar shows while nothing scrolls too, with no handle and
    -- its parts in their disabled colors; its handle is one piece.)
    if krol.feature.scrollBarOwnPlace then
        if not o or not q or not q.visible then return nil end
        local function tall(part) return type(part) == "table" and type(part.overlay) == "table" and isValue(part.overlay.source) and part.overlay.source.bottom - part.overlay.source.top or 0 end
        local function cut(x) return x < 0 and math.ceil(x) or math.floor(x) end
        local up = Rect:New(o.left, o.top, o.right, o.top + tall(w.c.upArrow))
        local down = Rect:New(o.left, o.bottom - tall(w.c.downArrow), o.right, o.bottom)
        local track = down.top - up.bottom
        local at, far, page = KrolBoot.barPlace(w, q)
        if far <= page then
            if krol.feature.scrollBarShownIdle then return { q = q, up = up, down = down, track = track, length = 0, idle = true } end
            return nil
        end
        local length = cut(track * page / far)
        if length <= 8 then length = 8 end
        local top = up.bottom + cut((track - length) * at / (far - page))
        -- (Games 23, 24, 25 and 01R: the length and the top rounded to the nearest, and the length at most the
        -- track's.)
        if krol.feature.scrollHandleRounded then
            length = math.min(track, math.max(8, math.floor(track * page / far + 0.5)))
            top = up.bottom + math.floor((track - length) * at / (far - page) + 0.5)
        end
        return { q = q, up = up, down = down, track = track, length = length, at = at, far = far, page = page,
                 handle = Rect:New(o.left, top, o.right, top + length) }
    end
    if not o or not q or (q.most or 0) <= 0 or not q.visible then return nil end
    local function tall(part) return type(part) == "table" and type(part.overlay) == "table" and isValue(part.overlay.source) and part.overlay.source.bottom - part.overlay.source.top or 0 end
    local up = Rect:New(o.left, o.top, o.right, o.top + tall(w.c.upArrow))
    local down = Rect:New(o.left, o.bottom - tall(w.c.downArrow), o.right, o.bottom)
    local track = down.top - up.bottom
    local b = q.bg.at or q.bg.c.onScreen
    local length = math.max(8, math.floor(track * (b.bottom - b.top) / math.max(q.total or 1, 1)))
    local top = up.bottom + math.floor((track - length) * (q.scrolled or 0) / q.most + 0.5)
    return { q = q, up = up, down = down, track = track, length = length, handle = Rect:New(o.left, top, o.right, top + length) }
end
local function barMove(w, q, to)
    -- (The shared bar: its own place moved, kept within its end, and told; see `KrolBoot.barTell`.)
    if krol.feature.scrollBarOwnPlace then
        w.barAt = to
        KrolBoot.barTell(w, q)
        return
    end
    to = math.max(0, math.min(q.most or 0, math.floor(to + 0.5)))
    if to == q.scrolled then return end
    if type(w.c.onEvent) == "function" then tell(w, "default", to, q.most) else q.scrolled = to end
end
local barHeld = nil  -- the bar being worked, the part of it, and for how many frames
local function barWork(x, y, down)
    local w = barHeld.w
    local parts = barParts(w)
    if not down or not parts then
        barHeld = nil
        return
    end
    local q = parts.q
    if parts.idle then
        barHeld = nil
        return
    end
    barHeld.frames = barHeld.frames + 1
    if krol.feature.scrollTrackTakesHandle and barHeld.part ~= "up" and barHeld.part ~= "down" then
        -- (Games 23, 24, 25 and 01R: a press in the track or on the handle takes the handle;
        -- in the track the place goes at once, and then at each move of the pointer, to the one that puts the handle's
        -- middle under the pointer: (pointer - the track's top - half the length, halved toward zero) over the room,
        -- kept within 0 and 1, times the end less the page, rounded to the nearest. No page step.)
        local moved = barHeld.lastY ~= nil and barHeld.lastY ~= y
        local jump = barHeld.frames == 1 and barHeld.part ~= "handle"
        barHeld.lastY = y
        local room = parts.track - parts.length
        local range = parts.far - parts.page
        if (jump or moved) and room > 0 and range > 0 then
            local share = (y - parts.up.bottom - math.floor(parts.length / 2)) / room
            share = math.max(0, math.min(1, share))
            barMove(w, q, math.floor(share * range + 0.5))
        end
    elseif barHeld.part == "handle" and krol.feature.scrollBarOwnPlace then
        -- (The shared bar: the handle kept in the track, and the place the nearest to its top.)
        local room = parts.track - parts.length
        local range = parts.far - parts.page
        if room > 0 and range > 0 then
            local top = math.max(0, math.min(room, math.floor(y - barHeld.grip - parts.up.bottom)))
            barMove(w, q, math.floor((top + math.floor(room / (2 * range))) * range / room))
        end
    elseif barHeld.part == "handle" then
        local room = parts.track - parts.length
        if room > 0 then barMove(w, q, (y - barHeld.grip - parts.up.bottom) / room * q.most) end
    elseif krol.feature.scrollBarOwnPlace then
        -- (Games 22 to 25 and 01R and the first Dossier game: an arrow moves the bar's place by one once as it is
        -- pressed, and while held with the pointer on it again after a third of a second and then every twentieth; a
        -- press in the track moves it by a page less one, once.)
        local now = (barHeld.since or 0) + (barHeld.frames == 1 and 0 or (KrolBoot.frameSeconds or 0))
        barHeld.since = now
        local on = barHeld.part == "up" and inRect(parts.up, x, y) or barHeld.part == "down" and inRect(parts.down, x, y)
        local due = barHeld.frames == 1
        if not due and on and now >= (barHeld.next or 0.33) then
            due = true
            barHeld.next = math.max(barHeld.next or 0.33, now - 0.05) + 0.05
        end
        if due and barHeld.part == "up" then barMove(w, q, parts.at - 1)
        elseif due and barHeld.part == "down" then barMove(w, q, parts.at + 1)
        elseif barHeld.frames == 1 then
            local page = parts.page - 1
            barMove(w, q, parts.at + (barHeld.part == "above" and -page or page))
        end
    elseif barHeld.frames == 1 or barHeld.frames > 12 then
        local step = tonumber(q.config.scrollPixels) or 6
        if barHeld.part == "up" then barMove(w, q, q.scrolled - step)
        elseif barHeld.part == "down" then barMove(w, q, q.scrolled + step)
        elseif barHeld.frames == 1 then
            local page = tonumber(w.c.pixelsToScroll) or step * 4
            barMove(w, q, q.scrolled + (barHeld.part == "above" and -page or page))
        end
    end
end

-- (The modern view draws the conversation's lines, its replies and the captions itself: the panels that show them
-- are neither drawn nor touched while it is on, though the game shows and fills them as ever. See "the modern view".)
local modernOwn = { convodialog = true, convodialogcontainer = true, convodialogdarkener = true, cctextdialog = true }
function KrolBoot.modernHides(p)
    return KrolBoot.modern == true and p.bg ~= nil and modernOwn[string.lower(tostring(p.bg.c.name))] == true
end

