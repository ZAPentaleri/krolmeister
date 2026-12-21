-- Part of the Krolmeister Project (2019-2026).
-- ── the values the system scenes read at once ───────────────────────────────────────────────────────────────
-- `Viewport.uiSize` is Rect(0, 0, 1024, 768) in games 26 to 32 (game 32's two words set once to those at its start);
-- `Rect.empty` a new Rect(0, 0, 0, 0). `Viewport.location` is where the view lies on the window, Viewport.size's
-- rectangle at the top left of Krolmeister's 1024 by 768 canvas, and `uiLocation` and `windowSize` the whole window,
-- Rect(0, 0, 1024, 768): the original's own values at its start in game 26, carried to that canvas.
Viewport.uiSize = Rect:New(0, 0, 1024, 768)
-- `Viewport.size` is the viewport object's rectangle, made Rect(0, 0, 1024, 690) by its constructor in each of games
-- 26 to 32 (no start-up script of theirs gives one): the view above the interface's strip of the 1024 by
-- 768 screen (krol.screen_width, krol.screen_height: luagame.cpp).
Viewport.size = Rect:New(0, 0, 1024, 690)
-- A node's turning areas in games 26 to 32 (no start-up script gives them), made from the view's size: a margin 47
-- wide at each side, down to 80 above the view's bottom, and the turn-about strip, those 80 across the bottom; for the
-- 1024 by 690 view the left (0, 0, 47, 610), the right (977, 0, 1024, 610) and the turn-about (0, 610, 1024, 690); see
-- the node in `KrolBoot.nodeTurning`.
KrolBoot.viewportConfig = KrolBoot.viewportConfig or {
    leftNodeHotspot = Rect:New(0, 0, 47, 610),
    rightNodeHotspot = Rect:New(977, 0, 1024, 610),
    uturnNodeHotspot = Rect:New(0, 610, 1024, 690),
}
do
    local was = rawmeta(Viewport)
    local before = was and was.__index
    setmetatable(Viewport, { __index = function(t, k)
        local s = rawget(t, "size")
        if k == "location" and s then return Rect:New(s.left, s.top, s.right, s.bottom) end
        if k == "uiLocation" or k == "windowSize" then return Rect:New(0, 0, 1024, 768) end
        if type(before) == "function" then return before(t, k) end
        if type(before) == "table" then return before[k] end
    end })
end
do
    local T = rawmeta(Rect)
    if T == nil then
        T = {}
        setmetatable(Rect, T)
    end
    local was = T.__index
    T.__index = function(t, k)
        if k == "empty" then return Rect:New(0, 0, 0, 0) end
        if type(was) == "function" then return was(t, k) end
        if type(was) == "table" then return was[k] end
    end
end

