-- Part of the Krolmeister Project (2019-2026).
-- ── a list box ────────────────────────────────────────────────────────────
-- Rows of text, one of which may be chosen, with a scroll bar of its own beside it. Only the game's hidden cheat
-- dialog has any. Its script gives the list's place and picture, the picture laid under the chosen row (whose
-- height is taken for a row's height), a margin, and the bar's place and pictures. A press chooses a row and
-- tells the list's script ("default", the row's number from zero, its text); a double click tells it
-- "listboxItemDblClick" (see `cheat.listMouse`). The original tells a list to add a row ("addText"), to
-- change a row's text ("setText": the row's number, the text), to choose a row ("setValue": the number), which
-- is told to the script as a click's choosing is, and to drop its rows ("collapse"). (The messages are the
-- original's own, as it and the game's interface use them, whose list is the one of Microsoft's published sample
-- interface: there choosing a row by a message does tell the list's owner, and a double click is told apart from a
-- choosing. The list's and the bar's layout follow the same interface:
-- a row is one less than the chosen-row picture's height (the font's height when there is no such picture);
-- as many rows show as fit the list's height; the bar lies where the script puts it, taller than the list
-- if the script says so; its arrows are as tall as their pictures and the track lies between them; the handle
-- is the track's share of rows showing among all rows, eight at the least, and is not there when all rows
-- show; an arrow moves one row, the track one row less than a page, and the handle follows the pointer.)
do
    local function rowTall(w)
        local chosen = type(w.c.selected) == "table" and w.c.selected.overlay
        local src = type(chosen) == "table" and chosen.source
        if isValue(src) and src.bottom > src.top + 1 then return src.bottom - src.top - 1 end
        -- (Games 20 to 25, 01R and the second Dossier game, with no picture for the chosen row: the font's height; the original's journal's
        -- headings in a 16 font are 16 apart.)
        if krol.feature.rowHeightFromFont then
            return math.max(1, math.floor(KrolBoot.fontSize(interfaceFace(type(w.c.font) == "table" and w.c.font or {}), 16) + 0.5))
        end
        return 18
    end
    -- (Games 22 to 25 and 01R: the rows lie inside the list's `border`, so many points in from each side: the
    -- original's journal's headings begin 4 points in and down from the list's corner, its script giving a border of
    -- 4.)
    local function rowsIn(w, o)
        local b = krol.feature.listRowsInsideBorder and tonumber(w.c.border) or 0
        if b == 0 then return o end
        return Rect:New(o.left + b, o.top + b, o.right - b, o.bottom - b)
    end
    local function showing(w, o)
        o = rowsIn(w, o)
        return math.max(1, math.floor((o.bottom - o.top) / rowTall(w)))
    end
    local function barOf(w)
        local bar = w.c.scrollBar
        if type(bar) ~= "table" or not isValue(bar.onScreen) then return nil end
        local o = widgetRect({ kind = "ScrollBar", c = bar, panel = w.panel })
        local own = widgetRect(w)
        if not o or not own then return nil end
        local function tall(part) return type(part) == "table" and type(part.overlay) == "table" and isValue(part.overlay.source) and part.overlay.source.bottom - part.overlay.source.top or 0 end
        local up = Rect:New(o.left, o.top, o.right, o.top + tall(bar.upArrow))
        local down = Rect:New(o.left, o.bottom - tall(bar.downArrow), o.right, o.bottom)
        local shown, rows = showing(w, own), #w.rows
        local track = down.top - up.bottom
        local length = rows > shown and math.max(8, math.floor(track * shown / rows)) or track
        local most = math.max(0, rows - shown)
        local top = up.bottom + (most > 0 and math.floor((track - length) * w.first / most + 0.5) or 0)
        return { all = o, up = up, down = down, track = Rect:New(o.left, up.bottom, o.right, down.top), length = length,
                 handle = Rect:New(o.left, top, o.right, top + length), shown = shown, most = most, bar = bar }
    end
    local function choose(w, index, told)
        if index < 0 or index >= #w.rows then
            w.sel = -1
            return
        end
        w.sel = index
        local o = widgetRect(w)
        local shown = o and showing(w, o) or 1
        if index < w.first then w.first = index end
        if index >= w.first + shown then w.first = index - shown + 1 end
        tell(w, told or "default", index, w.rows[index + 1])
    end
    -- (Games 19 to 22 and the Dossier games: a key going down on the focused list box. Enter and Space tell
    -- "listboxItemDblClick" with the row chosen; with rows, Page Up and Page Down move the choice a showing less one
    -- back or on, End and Home to the last and the first row, Up and Down by one, kept among the rows; a choice changed
    -- is shown and told as a press tells it. True when the key is one of these.)
    function cheat.listKey(w, code)
        -- (Games 23, 24, 25 and 01R: with no rows no key is taken; Enter and Space tell "listboxItemDblClick"; Page Up
        -- chooses a page (the rows showing) back, the first row at the least, Page Down a page on less one, the last at
        -- the most; End the last, Home the first, Up and Down one back and on. A row is chosen, shown and told only
        -- when it is another row there; the key is taken only then.)
        if krol.feature.listKeysTakenOnlyOnChange then
            local count = #w.rows
            if count == 0 then return false end
            local at = tonumber(w.sel) or -1
            if code == 13 or code == 32 then
                tell(w, "listboxItemDblClick", at, w.rows[at + 1])
                return true
            end
            local o = widgetRect(w)
            local page = o and showing(w, o) or 1
            local to = nil
            if code == 33 then to = math.max(0, at - page)
            elseif code == 34 then to = math.min(count - 1, at + page - 1)
            elseif code == 35 then to = count - 1 elseif code == 36 then to = 0
            elseif code == 38 then to = at - 1 elseif code == 40 then to = at + 1 end
            if to == nil or to == at or to < 0 or to >= count then return false end
            choose(w, to)
            return true
        end
        if code == 13 or code == 32 then
            local at = tonumber(w.sel) or -1
            tell(w, "listboxItemDblClick", at, w.rows[at + 1])
            return true
        end
        if not (code == 33 or code == 34 or code == 35 or code == 36 or code == 38 or code == 40) then return false end
        local count = #w.rows
        if count == 0 then return true end
        local at = tonumber(w.sel) or -1
        local o = widgetRect(w)
        local page = o and showing(w, o) or 1
        local to = at
        if code == 33 then to = at - page + 1 elseif code == 34 then to = at + page - 1
        elseif code == 35 then to = count - 1 elseif code == 36 then to = 0
        elseif code == 38 then to = at - 1 else to = at + 1 end
        to = math.max(0, math.min(count - 1, to))
        if to ~= at then choose(w, to) end
        return true
    end

    -- (The rows a list box shows.)
    function cheat.listShowing(w)
        local o = widgetRect(w)
        return o and showing(w, o) or 1
    end
    function cheat.listTold(w, verb, a, b)
        if verb == "addText" then
            w.rows[#w.rows + 1] = tostring(b or "")
        elseif verb == "collapse" then
            w.rows, w.sel, w.first = {}, -1, 0
        elseif verb == "setText" then
            local index = math.floor(tonumber(a) or -1)
            if index >= 0 and index < #w.rows then w.rows[index + 1] = tostring(b or "") end
        elseif verb == "setValue" then
            choose(w, math.floor(tonumber(a) or -1))
        elseif verb == "getValue" or verb == "getText" then
            return false
        else
            return false
        end
        return true
    end
    -- (The wheel given to a list box's own bar, games 23, 24, 25 and 01R: see `KrolBoot.interfaceWheel`. True when
    -- there was something to scroll. The six interfaces of games 19 to 22 and the Dossier games (`takesAll`): the box's
    -- bar is its own whether it draws one or not, and the box takes the wheel whether or not it moves.)
    function cheat.listWheel(w, notches, takesAll)
        local parts = barOf(w)
        if not parts and takesAll then
            local own = widgetRect(w)
            parts = own and { most = math.max(0, #w.rows - showing(w, own)) } or nil
        end
        if not parts or parts.most <= 0 then return takesAll == true end
        w.first = math.max(0, math.min(parts.most, w.first - notches))
        return true
    end

    -- The handle while the button is held on it.
    function cheat.listDrag(x, y, down)
        local w = cheat.listHeld.w
        -- (The rows held, games 19 to 22 and the Dossier games: see `cheat.listMouse`.)
        if cheat.listHeld.rows then
            local h = cheat.listHeld
            local o = widgetRect(w)
            if not o then cheat.listHeld = nil return end
            local px, py = panelPoint(w.panel, x, y)
            if not down then
                cheat.listHeld = nil
                if (tonumber(w.sel) or -1) ~= -1 and w.krolSelectAnchor ~= w.sel then tell(w, "default", w.sel, w.rows[w.sel + 1]) end
                return
            end
            if px == h.x and py == h.y then return end
            h.x, h.y = px, py
            local d = py - rowsIn(w, o).top
            local tall = rowTall(w)
            local row = w.first + (d < 0 and math.ceil(d / tall) or math.floor(d / tall))
            local shown, count = showing(w, o), #w.rows
            if row >= w.first and row < count and row < w.first + shown then
                w.sel = row
            elseif row < w.first then
                w.first = math.max(0, w.first - 1)
                w.sel = w.first
            elseif row >= w.first + shown then
                w.first = math.max(0, math.min(math.max(0, count - shown), w.first + 1))
                w.sel = math.min(count, w.first + shown) - 1
            else
                return
            end
            tell(w, "default", w.sel, w.rows[w.sel + 1])
            return
        end
        local parts = barOf(w)
        if not down or not parts or parts.most <= 0 then
            cheat.listHeld = nil
            return
        end
        -- (A held arrow: see `cheat.listMouse`.)
        if cheat.listHeld.arrow then
            local h = cheat.listHeld
            h.since = h.since + (KrolBoot.frameSeconds or 0)
            local box = h.arrow < 0 and parts.up or parts.down
            if inRect(box, x, y) and h.since >= h.next then
                h.next = math.max(h.next, h.since - 0.05) + 0.05
                w.first = math.max(0, math.min(parts.most, w.first + h.arrow))
            end
            return
        end
        local room = (parts.track.bottom - parts.track.top) - parts.length
        if room > 0 then
            w.first = math.max(0, math.min(parts.most, math.floor((y - cheat.listHeld.grip - parts.track.top) * parts.most / room + 0.5)))
        end
    end

    function cheat.listMouse(w, x, y, clicked, live, pressed)
        local o = widgetRect(w)
        if not o then return false end
        local parts = barOf(w)
        if parts and inRect(parts.all, x, y) then
            if live and parts.most > 0 then
                -- (The first Dossier game, in its interface: the arrows and the track act as the button
                -- goes down; an arrow held with the pointer on it steps again after a third of a second, then every
                -- twentieth.)
                -- (Games 22 to 25 and 01R the same, in game 22's interface.)
                local actsOnPress = krol.feature.listBarActsOnPress
                if pressed and inRect(parts.handle, x, y) then
                    cheat.listHeld = { w = w, grip = y - parts.handle.top }
                elseif actsOnPress and pressed then
                    if inRect(parts.up, x, y) then w.first = w.first - 1; cheat.listHeld = { w = w, arrow = -1, since = 0, next = 0.33 }
                    elseif inRect(parts.down, x, y) then w.first = w.first + 1; cheat.listHeld = { w = w, arrow = 1, since = 0, next = 0.33 }
                    elseif y < parts.handle.top then w.first = w.first - (parts.shown - 1)
                    elseif y >= parts.handle.bottom then w.first = w.first + (parts.shown - 1) end
                    w.first = math.max(0, math.min(parts.most, w.first))
                elseif clicked and not actsOnPress and not inRect(parts.handle, x, y) then
                    if inRect(parts.up, x, y) then w.first = w.first - 1
                    elseif inRect(parts.down, x, y) then w.first = w.first + 1
                    elseif y < parts.handle.top then w.first = w.first - (parts.shown - 1)
                    elseif y >= parts.handle.bottom then w.first = w.first + (parts.shown - 1) end
                    w.first = math.max(0, math.min(parts.most, w.first))
                end
            end
            return true
        end
        if not inRect(o, x, y) then return false end
        -- (Games 19 to 22 and the Dossier games: a press on a row showing chooses it and tells it ("default", even the
        -- row already chosen) and holds the rows: while held, each move of the pointer chooses the row under it and
        -- tells it again, above the rows the list goes back a row and chooses its first showing, below them on a row
        -- and chooses its last; let go, a row other than the one pressed is told once more. A press that is a double
        -- click (`KrolBoot.doubleClick`, Windows' rule) on a row showing chooses nothing and tells
        -- "listboxItemDblClick" with the row chosen. Games 23, 24, 25 and 01R: a press on a row
        -- chooses and tells it only when it is another row, a double click the same and then tells
        -- "listboxItemDblClick"; nothing is held.)
        if krol.feature.listPressChooses then
            if pressed and live then
                local index = w.first + math.floor((y - rowsIn(w, o).top) / rowTall(w))
                if index >= w.first and index < #w.rows and (krol.feature.listPressChoosesOnlyAnother or index < w.first + showing(w, o)) then
                    if krol.feature.listPressChoosesOnlyAnother then
                        if index ~= w.sel then choose(w, index) end
                        if KrolBoot.pressDouble then tell(w, "listboxItemDblClick", w.sel, w.rows[w.sel + 1]) end
                    elseif KrolBoot.pressDouble then
                        local at = tonumber(w.sel) or -1
                        tell(w, "listboxItemDblClick", at, w.rows[at + 1])
                        cheat.listHeld = { w = w, rows = true }
                    else
                        -- (The row a press began on, which Shift held leaves as it was.)
                        if not (KrolBoot.edit and KrolBoot.edit.shift) then w.krolSelectAnchor = index end
                        choose(w, index)
                        cheat.listHeld = { w = w, rows = true }
                    end
                end
            end
            return true
        end
        if clicked and live then
            local index = w.first + math.floor((y - rowsIn(w, o).top) / rowTall(w))
            if index >= 0 and index < #w.rows and index < w.first + showing(w, o) then
                local again = cheat.lastRow == w and cheat.lastIndex == index and (os.clock() * 1000) - (cheat.lastAt or -1e9) < 500
                cheat.lastRow, cheat.lastIndex, cheat.lastAt = w, index, (os.clock() * 1000)
                if again then
                    cheat.lastAt = nil
                    tell(w, "listboxItemDblClick", index, w.rows[index + 1])
                else
                    choose(w, index)
                end
            end
        end
        return true
    end

    function cheat.listDraw(w, o, x, y)
        local c = w.c
        -- (Games 19 to 22 and the Dossier games, in their interfaces: while the list is shown its picture closes
        -- 1 - 0.7^(30 x the frame's seconds) of the way toward its normal color and the chosen row's picture toward
        -- its part's pressed color, whatever the list's state, from clear at first; see `KrolBoot.partFade`.)
        local lib = krol.feature.listFades
        local selTint = lib and KrolBoot.partFade(w, "selected", c.selected, "pressed", 0.7) or nil
        picture(w.overlay, o, lib and KrolBoot.partFade(w, "box", c, "normal", 0.7) or nil)
        local margin, tall = tonumber(c.margin) or 0, rowTall(w)
        local how = type(c.font) == "table" and c.font or {}
        local color = type(c.fontStates) == "table" and c.fontStates.normal or nil
        local inner = rowsIn(w, o)
        -- (Games 19 to 22 and the Dossier games, in their interfaces: the rows' words fade too, at r 0.7. The
        -- chosen row's are lettered in the chosen part's words color, which closes toward its pressed color (its
        -- normal one when none is given; white when neither is) each frame the list is shown, from clear at first.
        -- Every other row keeps a words color of its own, from the list's normal words color as the row is added,
        -- closing toward the list's mouseOver words color (its normal one when none is given) while the row is the
        -- one under the pointer and toward its normal one otherwise, only in the frames it is drawn. The row under
        -- the pointer is set as the pointer moves over the list, or anywhere while the list holds the focus: the
        -- row its height counts to from the rows' top (cut toward that top), while it is one drawn and the pointer
        -- lies within the rows' words across; none otherwise; kept while the rows are held.)
        local selInk, overInk, normalInk, hover = nil, nil, nil, -1
        if lib then
            local function inkOf(of, state)
                local fs = type(of) == "table" and type(of.fontStates) == "table" and of.fontStates or {}
                if isValue(fs[state]) then return fs[state] end
                return isValue(fs.normal) and fs.normal or Color:New(255, 255, 255, 255)
            end
            w.selInk = KrolBoot.inkFade(w.selInk, inkOf(c.selected, "pressed"), 0.7)
            selInk, overInk, normalInk = w.selInk, inkOf(c, "mouseOver"), inkOf(c, "normal")
            if w.rowInksOf ~= w.rows then w.rowInks, w.rowInksOf = {}, w.rows end
            if cheat.listHeld and cheat.listHeld.w == w and cheat.listHeld.rows then
                hover = w.rowOver or -1
            elseif inRect(o, x, y) or KrolBoot.focusPressed == w then
                local dy = y - inner.top
                local index = w.first + (dy >= 0 and math.floor(dy / tall) or -math.floor(-dy / tall))
                if index >= w.first and index < #w.rows and index < w.first + showing(w, o)
                   and x >= inner.left + margin and x < inner.right - margin then hover = index end
            end
            w.rowOver = hover
        end
        -- (The list's own bar: drawn before the rows in games 19 to 22 and the Dossier games.)
        local function drawBar()
        local parts = barOf(w)
        if parts then
            -- (With every row showing there is no handle, and the bar's parts are in the colors their script
            -- gives for "disabled": so the original's bar does, and so it looked.)
            local bar = parts.bar
            -- (Games 19 to 22 and the Dossier games, in their interfaces: the list's own bar is drawn as a
            -- scroll bar is, every part fading toward the bar's state, r 0.8: disabled while every row shows or the
            -- panel cannot be used, focused while it holds the focus, else normal; nothing marks it under the
            -- pointer, the panel marking only its own controls. See `KrolBoot.controlFade`.)
            local state = nil
            if lib then
                state = (parts.most <= 0 or (w.panel and w.panel.enabled == false)) and "disabled"
                        or (KrolBoot.focusPressed == w and KrolBoot.focusOnBar) and "focus" or "normal"
            end
            local function part(of, at, key)
                if type(of) ~= "table" then return end
                local dim = parts.most <= 0 and type(of.renderStates) == "table" and of.renderStates.disabled or nil
                if state then dim = KrolBoot.partFade(w, key, of, state, 0.8) end
                picture(of.overlay, at, (state or isValue(dim)) and dim or nil)
            end
            part(bar, parts.track, "barTrack")
            part(bar.upArrow, parts.up, "barUp")
            part(bar.downArrow, parts.down, "barDown")
            if state then
                KrolBoot.partFade(w, "barHandle", bar.handle, state, 0.8)
                if parts.most > 0 then picture(type(bar.handle) == "table" and bar.handle.overlay or nil, parts.handle, w.partFades.barHandle) end
            elseif parts.most > 0 then part(bar.handle, parts.handle) end
        end
        end
        if lib then drawBar() end
        for k = 0, showing(w, o) - 1 do
            local index = w.first + k
            local text = w.rows[index + 1]
            if text == nil then break end
            local row = Rect:New(inner.left, inner.top + k * tall, inner.right, inner.top + (k + 1) * tall)
            local face, ink = how, color
            if index == w.sel and type(c.selected) == "table" then
                picture(c.selected.overlay, row, selTint)
                if type(c.selected.font) == "table" then face = c.selected.font end
                -- (The chosen row is lettered in its own part's color, white when the script gives none, as in the
                -- original, where the chosen row is brighter than the others.)
                ink = selInk or (type(c.selected.fontStates) == "table" and c.selected.fontStates.normal or Color:New(255, 255, 255, 255))
            elseif lib then
                ink = KrolBoot.inkFade(w.rowInks[index] or normalInk, index == hover and overInk or normalInk, 0.7)
                w.rowInks[index] = ink
            end
            textIn(text, cheat.face(face), false, isValue(ink) and ink or nil,
                   Rect:New(row.left + margin, row.top, row.right - margin, row.bottom), { horzAlign = face.horzAlign, vertAlign = face.vertAlign, wrap = false }, 255)
        end
        if not lib then drawBar() end
    end
end

