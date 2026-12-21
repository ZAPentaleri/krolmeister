-- Part of the Krolmeister Project (2019-2026).
-- ── scrolling panels and layouts ──────────────────────────────────────────
-- A scrolling panel lays the things it was asked to make in rows, left to right, starting a new row when the next will
-- not fit; a line of text with no height of its own is as tall as its words, wrapped at its width. If the rows are
-- taller than the panel, the panel shows their end; its bar, if it has one, scrolls back. What a scrolling panel lays
-- out: the things made in it at run time, and those of its own whose place has no height (a line of text sized by its
-- words, as game 23's conversation gives its caption, above the replies made after it). A hidden one of its own takes
-- no room. (Games 22 to 25 and 01R lay out every shown thing; games 19, 20 and 21 and the two Dossier games the same,
-- their interfaces' layout, its list and the panel's drawing being game 22's. Their rows are placed as below but for
-- the second Dossier game's, placed as games 22 to 25 and 01R's.)
local function laidOut(w)
    if krol.feature.laysPlacedThings then return w.kind ~= "Bg" and w.place ~= nil and not w.hidden end
    if krol.feature.laysEveryShownThing then
        return w.kind ~= "Bg" and not w.hidden
    end
    if w.made then return true end
    local o = w.c.onScreen
    return w.kind ~= "Bg" and not w.hidden and isValue(o) and o.bottom - o.top <= 0
end
-- (Games 22 to 25 and 01R: a scrolling panel lays out every thing of its own that shows but its background, in the
-- order made, whether made with the panel or later; one with no height is as tall as its words. Laid by its first
-- order, left to right or right to left (no other order lays anything), from the border's corner; a thing that would
-- pass the far border, even the first of a row, begins a new row at the border, below the lowest of the rows before by
-- the offset down. Games 19 to 25, 01R and the two Dossier games: a thing whose making asked it is laid out
-- first, the one asked last before the others, and the rest in the order made; the laying out leaves the panel's scroll
-- as it is, with no bound, so a panel scrolled past its contents' end stays so until it is told another place.) (A
-- panel's things in the order its layout keeps them: those asked ahead first, the latest first, then the rest in the
-- order made. Also the order of games 22 to 25 and 01R's inventory, see `KrolBoot.heldInOrder`.)
function KrolBoot.layOrder(p)
    local ahead, rest = {}, {}
    for i = 1, #p.list do
        local w = p.list[i]
        if w.layAhead then ahead[#ahead + 1] = w else rest[#rest + 1] = w end
    end
    if #ahead == 0 then return p.list end
    table.sort(ahead, function(a, c) return a.layAhead > c.layAhead end)
    for i = 1, #rest do ahead[#ahead + 1] = rest[i] end
    return ahead
end
function KrolBoot.layPanelByOrder(p, b, layout)
    local order = layout.primaryOrder
    local border = isValue(layout.border) and layout.border or Rect:New(0, 0, 0, 0)
    local gapX = isValue(layout.offset) and layout.offset.x or 0
    local gapY = isValue(layout.offset) and layout.offset.y or 0
    local panelWide = b.right - b.left
    local fromRight = order == "rightToLeft"
    local lays = order == nil or order == "leftToRight" or fromRight
    local near, far = fromRight and border.right or border.left, fromRight and border.left or border.right
    local x, y, lowest = near, border.top, border.top
    local seq = KrolBoot.layOrder(p)
    for i = 1, #seq do
        local w = seq[i]
        if not lays then break end
        if w ~= p.bg and w.kind ~= "Bg" and not w.hidden then
            local o = w.c.onScreen or emptyRect
            local width, height = o.right - o.left, o.bottom - o.top
            if height <= 0 then
                local text = words(w.text, w.auto)
                local how = type(w.c.font) == "table" and w.c.font or {}
                local f = fontNamed(how.name) or fontNamed("UIFont") or {}
                -- (Games 22 to 25 and 01R, as game 22's interface does: the height is that of the words as the thing
                -- lays them, wrapped only when its font asks, as they are drawn.)
                local wraps = how.wrap ~= false
                if krol.feature.layWrapsOnlyAsked then wraps = how.wrap == true end
                height = (text and text ~= "") and math.ceil(krol.text_measure(text, faceKind(f, false), KrolBoot.fontSize(f), math.max(width, 8), wraps)) or 0
            end
            if x + width > panelWide - far then x, y = near, lowest + gapY end
            local left = fromRight and (panelWide - x - width) or x
            w.place = Rect:New(left, y, left + width, y + height)
            x = x + width + gapX
            lowest = math.max(lowest, y + height)
        end
    end
    p.total = lowest
    p.most = math.max(0, p.total - (b.bottom - b.top))
    -- (The shared panel gives the bar it names its end as it lays out: see `KrolBoot.barSpan`.)
    if KrolBoot.barLaid then KrolBoot.barLaid(p) end
end
function layPanel(p)
    if not p or not p.scrolls or not p.bg then return end
    local b = p.bg.at or p.bg.c.onScreen
    if not b then return end
    local layout = type(p.config.layout) == "table" and p.config.layout or {}
    -- (Games 19 to 25, 01R and both Dossier games: the panel laid out in its layout's order, and the same making's
    -- yes (see `UI:CreateObject`); the first Dossier game's is game 19's, function for function.)
    if krol.feature.scrollLaysByOrder then return KrolBoot.layPanelByOrder(p, b, layout) end
    local gapX = isValue(layout.offset) and layout.offset.x or 0
    local gapY = isValue(layout.offset) and layout.offset.y or 0
    local wide, x, y, row = b.right - b.left, 0, 0, 0
    for i = 1, #p.list do
        local w = p.list[i]
        if laidOut(w) then
            local o = w.c.onScreen or emptyRect
            local width, height = o.right - o.left, o.bottom - o.top
            if height <= 0 then
                local text = words(w.text, w.auto)
                local how = type(w.c.font) == "table" and w.c.font or {}
                local f = fontNamed(how.name) or fontNamed("UIFont") or {}
                height = (text and text ~= "") and math.ceil(krol.text_measure(text, faceKind(f, false), KrolBoot.fontSize(f), math.max(width, 8), how.wrap ~= false)) or 0
            end
            if x > 0 and x + width > wide then
                x, y, row = 0, y + row + gapY, 0
            end
            w.place = Rect:New(x, y, x + width, y + height)
            x = x + width + gapX
            row = math.max(row, height)
        end
    end
    p.total = y + row
    p.most = math.max(0, p.total - (b.bottom - b.top))
    p.scrolled = p.most
end
local function layItems() layPanel(itemsIn) end

-- A panel that is not a scrolling one but names a layout (the later games' strips of buttons) has its things placed by
-- it, and their own places give only their sizes: in the order made, from the edge the first order names (left, or
-- right for "rightToLeft"), inset by the layout's border, offset across apart; one that would pass the far edge begins
-- a new row, offset down below. A hidden thing takes no room. (The offset taken as for a scrolling panel. That hidden
-- things take no room fits the scripts: each Show button has a Hide twin, one of the two always hidden, and the
-- two take turns in one place. The orders down and up lay nothing out in games 22 to 25 and 01R (below); the scripts of
-- games 19, 20 and 21 and the Dossier games give only leftToRight and rightToLeft and games 26 to 32 have no such
-- panels.)
local function layFlow(p)
    local layout = p.config.layout
    if p.scrolls or type(layout) ~= "table" or not p.bg then return end
    local b = p.bg.at or p.bg.c.onScreen
    if not b then return end
    local border = isValue(layout.border) and layout.border or Rect:New(0, 0, 0, 0)
    local gapX = isValue(layout.offset) and layout.offset.x or 0
    local gapY = isValue(layout.offset) and layout.offset.y or 0
    local wide = (b.right - b.left) - border.left - border.right
    local fromRight = layout.primaryOrder == "rightToLeft"
    -- (Games 22 to 25 and 01R, as game 22's interface does: only the two orders across lay anything out, as for a
    -- scrolling panel (see `KrolBoot.layPanelByOrder`); and the test for a new row is made for a row's first thing
    -- too.)
    local acrossOnly = krol.feature.flowLaysAcrossOnly
    if acrossOnly and not (layout.primaryOrder == nil or layout.primaryOrder == "leftToRight" or fromRight) then return end
    local x, y, row = 0, border.top, 0
    for i = 1, #p.list do
        local w = p.list[i]
        if w ~= p.bg and not w.hidden then
            local o = w.c.onScreen or Rect:New(0, 0, 0, 0)
            local width, height = o.right - o.left, o.bottom - o.top
            if height <= 0 then
                local text = words(w.text, w.auto)
                local how = type(w.c.font) == "table" and w.c.font or {}
                local f = fontNamed(how.name) or fontNamed("UIFont") or {}
                height = (text and text ~= "") and math.ceil(krol.text_measure(text, faceKind(f, false), KrolBoot.fontSize(f), math.max(width, 8), how.wrap ~= false)) or 0
            end
            if (x > 0 or acrossOnly) and x + width > wide then
                x, y, row = 0, y + row + gapY, 0
            end
            local left = fromRight and (b.right - b.left - border.right - x - width) or (border.left + x)
            w.place = Rect:New(left, y, left + width, y + height)
            x = x + width + gapX
            row = math.max(row, height)
        end
    end
end
local function layFlows()
    for i = 1, #panels do layFlow(panels[i]) end
end

-- The scripts ask a named scrolling panel to make a thing and to unmake one. The panel's own script makes it;
-- it is then laid out with the panel's others.
UI = {}
function UI:CreateObject(panelName, name, kind, ...)
    local bg = widgets[string.lower(tostring(panelName))]
    local p = bg and bg.panel
    -- (The maker is given with the panel, or set on the panel afterward: game 23's journal does that. Games 22 to 25
    -- and 01R, as game 22's interface does: one set afterward takes the place of the one given.)
    local maker = p and (krol.feature.panelMakerSetAfterWins and (rawget(p, "createObject") or p.config.createObject)
                         or (p.config.createObject or rawget(p, "createObject")))
    if type(maker) ~= "function" then return false end
    local before = #p.list
    local ok, made = pcall(maker, name, kind, ...)
    if not ok then
        note("a panel's making of a thing stopped: " .. tostring(made))
        return false
    end
    for i = before + 1, #p.list do
        p.list[i].made = true
        -- (A line of text is named for its words: it shows them until told otherwise.)
        if p.list[i].text == nil then p.list[i].text = name end
    end
    if #p.list > before then p.lastMade = p.list[#p.list] end
    layPanel(p)
    -- (Games 19 to 25, 01R and the two Dossier games: when the call's last yes or no says yes and the
    -- panel's script answered yes, the thing the panel made last is put first in the panel's laying out, and the panel
    -- laid out again; its scroll is left as it is.)
    if krol.feature.madeThingLaidAhead then
        if select(2, ...) == true and made and p.lastMade and p.lastMade.panel == p then
            KrolBoot.layAheadCount = (KrolBoot.layAheadCount or 0) + 1
            p.lastMade.layAhead = KrolBoot.layAheadCount
            layPanel(p)
        end
    end
    return #p.list > before
end
function UI:DestroyObject(name)
    local key = string.lower(tostring(name))
    local w = widgets[key]
    -- (Games 19 and 20: the panels are searched in order, each one's things from its first, for the first made thing of
    -- that name, case aside, and that one is unmade; two things made under one name, as two replies of one sound,
    -- take two calls, and the name then stays with the other.)
    local function sameName(x)
        return x.made and x.c and x.c.name ~= nil and string.lower(tostring(x.c.name)) == key
    end
    if krol.feature.destroyFirstByName then
        w = nil
        for _, q in ipairs(panels) do
            for i = 1, #q.list do
                if sameName(q.list[i]) then w = q.list[i] break end
            end
            if w then break end
        end
    end
    if not w or not w.made then return false end
    local p = w.panel
    for i = #p.list, 1, -1 do
        if p.list[i] == w then table.remove(p.list, i) end
    end
    if widgets[key] == w or not krol.feature.destroyFirstByName then
        widgets[key] = nil
        if krol.feature.destroyFirstByName then
            for _, q in ipairs(panels) do
                for i = 1, #q.list do
                    if sameName(q.list[i]) then widgets[key] = q.list[i] end
                end
            end
        end
    end
    layPanel(p)
    return true
end

Player = {}
Player.name = "Nancy"
Player.curViewableStream = ""  -- (the stream of the item being looked at, games 22 to 25 and 01R; see `KrolBoot.itemChosen`)
