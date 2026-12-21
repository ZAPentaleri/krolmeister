-- Part of the Krolmeister Project (2019-2026).
-- ── the edit box ──────────────────────────────────────────────────────────
-- (Games 22 to 25, 01R and D01, as game 22's interface does: the edit box keeps a typing mark, the start of a
-- choosing and the first letter shown. A press puts the mark at the letter clicked and drops the choosing, a drag
-- chooses; Home, End, Left and Right move the mark, with Shift choosing and with Ctrl going by words; Delete and
-- Backspace take away the choosing or the letter after or before the mark; typing takes the choosing's place; the
-- text shown follows the mark; the mark blinks at the system's caret time, 530 thousandths of a second unless set
-- otherwise; the choosing is laid on the script's selectedTextBackColor and lettered in its selectedTextColor.
-- "setText" puts the mark at the end and chooses all only when its number is not 0; "addText" adds at the end and
-- chooses nothing. Copying, cutting, pasting and Insert's overwriting: see `KrolBoot.editKeys`.)
KrolBoot.edit = {}
do
    local edit = KrolBoot.edit
    local function face(w)
        local how = type(w.c.font) == "table" and w.c.font or {}
        local f = interfaceFace(how) or {}
        return f, faceKind(f, false), KrolBoot.fontSize(f), how
    end
    local function wide(w, s)
        if s == "" then return 0 end
        local _, kind, size = face(w)
        local _, x = krol.text_measure(s, kind, size, 4000, false)
        return x or 0
    end
    function edit.text(w) return words(w.text, w.auto) or "" end
    local function set(w, s)
        w.text, w.auto = s, false
        w.caret = math.max(0, math.min(#s, w.caret or #s))
    end
    function edit.setText(w, s, chooseAll)
        w.caret = #edit.text(w)
        w.anchor = chooseAll and 0 or nil
        w.firstShown = 0
    end
    function edit.addText(w, s)
        local now = edit.text(w) .. tostring(s or "")
        set(w, now)
        w.caret, w.anchor = #now, nil
    end
    local function chosen(w)
        if w.anchor == nil or w.anchor == w.caret then return nil end
        return math.min(w.anchor, w.caret), math.max(w.anchor, w.caret)
    end
    -- (An empty choosing, its start at the mark, is dropped: what is typed or pasted next does not lengthen it into
    -- a choosing of its own.)
    local function cutChosen(w, s)
        local a, b = chosen(w)
        if not a then
            w.anchor = nil
            return s, false
        end
        w.caret, w.anchor = a, nil
        return string.sub(s, 1, a) .. string.sub(s, b + 1), true
    end
    function edit.typeChar(w, ch)
        local s = edit.text(w)
        w.caret = math.max(0, math.min(#s, w.caret or #s))
        local cut
        s, cut = cutChosen(w, s)
        if ch == "\b" then
            if not cut and w.caret > 0 then
                s = string.sub(s, 1, w.caret - 1) .. string.sub(s, w.caret + 1)
                w.caret = w.caret - 1
            end
        elseif w.overwrite and not cut and w.caret < #s then
            -- (Insert flipped to overwriting: the letter after the mark is replaced.)
            s = string.sub(s, 1, w.caret) .. ch .. string.sub(s, w.caret + 2)
            w.caret = w.caret + #ch
        else
            s = string.sub(s, 1, w.caret) .. ch .. string.sub(s, w.caret + 1)
            w.caret = w.caret + #ch
        end
        set(w, s)
        return s
    end
    -- (In all six interfaces: copying puts the choosing on the system's clipboard, cutting copies it and
    -- takes it away, pasting puts the clipboard's text in the choosing's place, the mark after it.)
    function edit.copy(w)
        local a, b = chosen(w)
        if a then krol.clipboard_copy(string.sub(edit.text(w), a + 1, b)) end
    end
    function edit.cut(w)
        edit.copy(w)
        local s = edit.text(w)
        w.caret = math.max(0, math.min(#s, w.caret or #s))
        s = cutChosen(w, s)
        set(w, s)
    end
    function edit.paste(w)
        local s = edit.text(w)
        w.caret = math.max(0, math.min(#s, w.caret or #s))
        s = cutChosen(w, s)
        local add = krol.clipboard() or ""
        s = string.sub(s, 1, w.caret) .. add .. string.sub(s, w.caret + 1)
        w.caret = w.caret + #add
        set(w, s)
    end
    local function wordStep(s, at, by)
        if by < 0 then
            while at > 0 and string.sub(s, at, at) == " " do at = at - 1 end
            while at > 0 and string.sub(s, at, at) ~= " " do at = at - 1 end
        else
            while at < #s and string.sub(s, at + 1, at + 1) ~= " " do at = at + 1 end
            while at < #s and string.sub(s, at + 1, at + 1) == " " do at = at + 1 end
        end
        return at
    end
    -- (A key going down: 35 End, 36 Home, 37 Left, 39 Right, 46 Delete. True when the box changed its text.)
    function edit.key(w, code, shift, ctrl)
        local s = edit.text(w)
        w.caret = math.max(0, math.min(#s, w.caret or #s))
        if code == 46 then
            local cut
            s, cut = cutChosen(w, s)
            if not cut and w.caret < #s then s = string.sub(s, 1, w.caret) .. string.sub(s, w.caret + 2) end
            set(w, s)
            return true
        end
        local to = w.caret
        if code == 36 then to = 0
        elseif code == 35 then to = #s
        elseif code == 37 then to = ctrl and wordStep(s, w.caret, -1) or math.max(0, w.caret - 1)
        elseif code == 39 then to = ctrl and wordStep(s, w.caret, 1) or math.min(#s, w.caret + 1)
        else return false end
        if shift then
            if w.anchor == nil then w.anchor = w.caret end
        else
            w.anchor = nil
        end
        w.caret = to
        return false
    end
    -- (Games 22 to 25 and 01R, in each one's interface: the box's words lie within
    -- its place less its `spacing` (zero if none is given) on every side; the box has no border.)
    local function textRect(w, o)
        local n = krol.feature.editBoxSpacing and type(w.c.spacing) == "number" and math.floor(w.c.spacing) or 0
        if n == 0 then return o end
        return Rect:New(o.left + n, o.top + n, o.right - n, o.bottom - n)
    end
    edit.textRect = textRect
    local function letterAt(w, o, x)
        o = textRect(w, o)
        local s = edit.text(w)
        local from = wide(w, string.sub(s, 1, w.firstShown or 0))
        local want = x - o.left + from
        local best, bestD = 0, math.huge
        for i = 0, #s do
            local d = math.abs(wide(w, string.sub(s, 1, i)) - want)
            if d < bestD then best, bestD = i, d end
        end
        return best
    end
    function edit.press(w, o, x)
        w.caret, w.anchor = letterAt(w, o, x), nil
        edit.dragging = w
    end
    function edit.drag(o, x, down)
        local w = edit.dragging
        if not w then return end
        if not down then edit.dragging = nil return end
        local at = letterAt(w, o, x)
        if at ~= w.caret then
            if w.anchor == nil then w.anchor = w.caret end
            w.caret = at
        end
    end
    function KrolBoot.editDraw(w, c, o, typing)
        local s = edit.text(w)
        local f, kind, size, how = face(w)
        -- (Games 22 to 25 and 01R, in each one's interface: the words lie in the box's
        -- text place (`textRect`); the chosen part's ground and the typing mark fill that place's whole height; the
        -- chosen part is drawn in the script's colors or else white on black, and the mark, two pixels wide around
        -- the letter's edge, in the script's `caretColor` or else black.)
        local fixedLook = krol.feature.editBoxFixedLook
        o = textRect(w, o)
        w.caret = math.max(0, math.min(#s, w.caret or #s))
        w.firstShown = math.max(0, math.min(w.firstShown or 0, w.caret))
        local room = o.right - o.left
        while w.firstShown < w.caret and wide(w, string.sub(s, w.firstShown + 1, w.caret)) > room do w.firstShown = w.firstShown + 1 end
        local shift = wide(w, string.sub(s, 1, w.firstShown))
        local tall = krol.text_measure("Ag", kind, size, 4000, false) or size
        local mid = (o.top + o.bottom) / 2
        local top, bottom = math.floor(mid - tall / 2), math.ceil(mid + tall / 2)
        if fixedLook then top, bottom = o.top, o.bottom end
        local color = type(c.fontStates) == "table" and c.fontStates.normal or nil
        if not w.enabled and type(c.fontStates) == "table" and isValue(c.fontStates.disabled) then color = c.fontStates.disabled end
        if not isValue(color) then color = colors[0] and colors[0].normal end
        krol.clip(o.left, o.top, o.right, o.bottom)
        local lay = setmetatable({ horzAlign = "left", wrap = false }, { __index = interfaceLay(how, "EditBox") })
        local a, b = chosen(w)
        local function xAt(i) return o.left + wide(w, string.sub(s, 1, i)) - shift end
        local back = c.selectedTextBackColor
        if fixedLook and not isValue(back) then back = { r = 0, g = 0, b = 0, a = 255 } end
        local chosenColor = c.selectedTextColor
        if fixedLook and not isValue(chosenColor) then chosenColor = { r = 255, g = 255, b = 255, a = 255 } end
        -- (Games 23 to 01R: the chosen part's ground and the caret are filled rectangles, and the words are taken by
        -- the box's own place, through the panel's rectangle; see `KrolBoot.panelClip`.)
        if a and (isValue(back) or (fixedLook and type(back) == "table")) then
            KrolBoot.thingFill(math.max(o.left, math.floor(xAt(a))), top, math.min(o.right, math.ceil(xAt(b))), bottom, back.r or 255, back.g or 255, back.b or 255, back.a or 255)
        end
        if s ~= "" then textIn(s, f, false, color, Rect:New(o.left - math.floor(shift), o.top, o.right + 4000, o.bottom), lay, 255, o) end
        if a and (isValue(chosenColor) or (fixedLook and type(chosenColor) == "table")) then
            textIn(string.sub(s, a + 1, b), f, false, chosenColor, Rect:New(math.floor(xAt(a)), o.top, o.right + 4000, o.bottom), lay, 255, o)
        end
        local blink = 0.53
        local caretColor = color
        if fixedLook then
            caretColor = isValue(c.caretColor) and c.caretColor or { r = 0, g = 0, b = 0, a = 255 }
        end
        if typing and math.floor(os.clock() / blink) % 2 == 0 and (isValue(caretColor) or fixedLook) then
            local x = math.floor(xAt(w.caret))
            local x0, x1 = x, x + 1
            if fixedLook then x0, x1 = x - 1, x + 1 end
            KrolBoot.thingFill(x0, top, x1, bottom, caretColor.r or 0, caretColor.g or 0, caretColor.b or 0, caretColor.a or 255)
        end
        krol.clip()
    end
end
-- (The keys that move an edit box's mark or delete, as they go down.)
function KrolBoot.editKeys(list)
    if not krol.feature.interfaceEditBox then return end
    for i = 1, #list do
        local code, down = math.abs(list[i]), list[i] > 0
        if code == 16 then KrolBoot.edit.shift = down
        elseif code == 17 then KrolBoot.edit.ctrl = down
        elseif down and ((KrolBoot.edit.ctrl and (code == 67 or code == 88 or code == 86 or code == 45)) or (KrolBoot.edit.shift and code == 45)) then
            -- (In game 22's interface: Ctrl+C and Ctrl+Insert copy, Ctrl+X cuts, Ctrl+V and Shift+Insert paste; a cut
            -- or Ctrl+V's paste tells the script of the change, Shift+Insert's does not. Games 23, 24, 25 and 01R:
            -- Shift+Insert's paste and Ctrl+Insert's copy both tell the script as Ctrl+V's paste does; Ctrl+C's copy
            -- does not.)
            local box = typingBox()
            if box then
                local e = KrolBoot.edit
                local insertTells = krol.feature.insertPasteTells
                if code == 67 or (code == 45 and e.ctrl) then
                    e.copy(box)
                    if code == 45 and insertTells then tell(box, "default", nil, e.text(box)) end
                elseif code == 45 then
                    e.paste(box)
                    box.allChosen = nil
                    if insertTells then tell(box, "default", nil, e.text(box)) end
                else
                    if code == 88 then e.cut(box) else e.paste(box) end
                    box.allChosen = nil
                    tell(box, "default", nil, e.text(box))
                end
            end
        elseif down and KrolBoot.edit.ctrl and code == 65 and krol.feature.ctrlAChoosesAll then
            -- (Ctrl+A, the character it types, chooses the whole text when nothing is chosen, the mark at its end, and
            -- tells nothing: games 19 to 22 and the Dossier games.)
            local box = typingBox()
            if box and (box.anchor == nil or box.anchor == box.caret) then
                box.anchor, box.caret, box.allChosen = 0, #KrolBoot.edit.text(box), nil
            end
        elseif down and code == 45 then
            -- (Insert alone flips the box between inserting and overwriting, as in game 22's interface.)
            local box = typingBox()
            if box then box.overwrite = not box.overwrite end
        elseif down and (code == 35 or code == 36 or code == 37 or code == 39 or code == 46) then
            local box = typingBox()
            if box and KrolBoot.edit.key(box, code, KrolBoot.edit.shift, KrolBoot.edit.ctrl) then
                box.allChosen = nil
                tell(box, "default", nil, KrolBoot.edit.text(box))
            end
        end
    end
end

