-- Part of the Krolmeister Project (2019-2026).
-- ── an overlay drawn at once (games 26 to 32) ─────────────────────────────────────────────────────────────────
-- `ovl:Draw{ source = ..., onScreen = ..., modColor = ... }`, called while drawing (an Override's Render): the
-- overlay's picture drawn there and then, each field given taking the place of the overlay's own and the others its own,
-- its color with the overlay's alpha and at its own transform, whether or not the overlay itself is active or shown.
do
    local drawOverlay = inner.draw.Overlay
    function Methods:Draw(t)
        local r = krol.backing(self)
        t = type(t) == "table" and t or {}
        local was = { r.source, r.onScreen, r.modColor }
        if rawmeta(t.source) == Rect then r.source = t.source end
        if rawmeta(t.onScreen) == Rect then r.onScreen = t.onScreen end
        if rawmeta(t.modColor) == Color then r.modColor = t.modColor end
        local ok, why = pcall(drawOverlay, r, self)
        r.source, r.onScreen, r.modColor = was[1], was[2], was[3]
        if not ok then error(why, 0) end
    end
end
-- ── an overlay's default rectangles (games 30 to 32) ───────────────────────────────────────────────────────────
-- `ovl:DefaultRects()`: the overlay's source and onScreen set to what it shows gives them: a picture's source the whole
-- picture, its onScreen the place a flat overlay entry keeps with it, else the whole picture at the origin; a film's
-- (a name ending _BG, _ANIM or _CNV) both its whole frame at the origin, or for a Bink 2 film its own place kept at the
-- end of its file, its source that place's size (`KrolBoot.defaultRects`). Nothing to show: both empty at the origin.
if krol.feature.overlayCopies or krol.feature.overlayDrawAndDefaultRectsFixed then
    function Methods:DefaultRects()
        local r = krol.backing(self)
        local v = {}
        if type(r.ovl) == "string" and r.ovl ~= "" then v = KrolBoot.defaultRects(r.ovl) end
        r.source = Rect:New(v[1] or 0, v[2] or 0, v[3] or 0, v[4] or 0)
        r.onScreen = Rect:New(v[5] or 0, v[6] or 0, v[7] or 0, v[8] or 0)
    end
end
-- ── an overlay's copies (games 31 and 32) ─────────────────────────────────────────────────────────────────────
-- `ovl:Copy()` keeps, in a slot of the overlay's own, its source, onScreen and modColor, its alpha as shown then and
-- its localTransform, and gives the slot's number (from 0): a slot let go is taken first, the last let go first, else a
-- new one at the end. `ovl:DeleteCopy(n)` (n a number, Lua's argument error else, rounded to the nearest, halves to the
-- even one) lets slot n go if it holds a copy, else nothing. `ovl:GetCopies()` gives a table by slot number of each
-- copy's source, onScreen, modColor, alpha and transform: the copy's localTransform times the parent's transform of
-- that moment. Each frame the overlay is drawn when it shows, then every copy in slot order, whether or not the overlay
-- itself is active or visible: its picture and tree as they are then, with the copy's own fields, its transform as
-- above. The original sets the overlay's localTransform to each copy's in turn, for GetCopies and for drawing, and does
-- not set it back: after either the overlay keeps the last copy's (done so here). No save keeps the copies.
if krol.feature.overlayCopies then
    local function copied(v)
        local mt = rawmeta(v)
        if mt == Rect then return Rect:New(v.left, v.top, v.right, v.bottom) end
        if mt == Color then return Color:New(v.a, v.r, v.g, v.b) end
        return v
    end
    local function parentTransform(r)
        local p = r.attachedTo and krol.backing(r.attachedTo)
        if p == nil then
            -- (Attached to none: its stream's node is its parent, see `refresh`.)
            local own = r.krolStreamMadeIn
            return own and isMatrix(own.transform) and own.transform or nil
        end
        return isMatrix(p.transform) and p.transform or nil
    end
    local function worldOf(r, lt)
        local pt = parentTransform(r)
        return pt and lt * pt or lt
    end
    -- (The overlay left with the last copy's localTransform, its own transform and its children's worked again.)
    local function keepLast(r, last)
        if last ~= nil and not rawequal(r.localTransform, last.localTransform) then
            r.localTransform = last.localTransform
            refresh(r)
        end
    end
    function Methods:Copy()
        local r = krol.backing(self)
        local list = r.krolCopies
        if list == nil then
            list = { free = -1, live = 0 }
            r.krolCopies = list
        end
        local n = list.free
        if n ~= -1 then
            list.free = list[n + 1].nextFree
        else
            n = #list
            list[n + 1] = {}
        end
        local lt = isMatrix(r.localTransform) and r.localTransform or Matrix.identity
        local slot = list[n + 1]
        slot.source, slot.onScreen, slot.modColor = copied(r.source), copied(r.onScreen), copied(r.modColor)
        slot.alpha, slot.localTransform, slot.live, slot.nextFree = tonumber(r.alpha) or 1, lt * Matrix.identity, true, nil
        list.live = list.live + 1
        return n
    end
    function Methods:DeleteCopy(...)
        local v = ...
        local x = tonumber(v)
        if x == nil then KrolBoot.typeError(2, 1, "DeleteCopy", "number", v, select("#", ...) > 0) end
        local n = math.floor(x)
        local d = x - n
        if d > 0.5 or (d == 0.5 and n % 2 == 1) then n = n + 1 end
        local list = krol.backing(self).krolCopies
        if list == nil or n < 0 or n >= #list or not list[n + 1].live then return end
        local slot = list[n + 1]
        slot.live, slot.nextFree = false, list.free
        list.free = n
        list.live = list.live - 1
    end
    function Methods:GetCopies()
        local r = krol.backing(self)
        local out = {}
        local last = nil
        for i, slot in ipairs(r.krolCopies or {}) do
            if slot.live then
                out[i - 1] = { source = slot.source or Rect:New(0, 0, 0, 0), onScreen = slot.onScreen or Rect:New(0, 0, 0, 0),
                               modColor = slot.modColor or Color:New(255, 255, 255, 255), alpha = slot.alpha,
                               transform = worldOf(r, slot.localTransform) }
                last = slot
            end
        end
        keepLast(r, last)
        return out
    end
    local shownOverlay = inner.draw.Overlay
    inner.draw.Overlay = function(r, u)
        if r.visible ~= false then shownOverlay(r, u) end
        local list = r.krolCopies
        if list == nil or list.live == 0 then return end
        local was = { r.source, r.onScreen, r.modColor, r.alpha, r.transform }
        local last = nil
        local ok, why = true, nil
        for _, slot in ipairs(list) do
            if slot.live then
                r.source, r.onScreen, r.modColor = slot.source, slot.onScreen, slot.modColor
                r.alpha, r.transform = slot.alpha, worldOf(r, slot.localTransform)
                last = slot
                ok, why = pcall(shownOverlay, r, u)
                if not ok then break end
            end
        end
        r.source, r.onScreen, r.modColor, r.alpha, r.transform = was[1], was[2], was[3], was[4], was[5]
        if not ok then error(why, 0) end
        keepLast(r, last)
    end
end

