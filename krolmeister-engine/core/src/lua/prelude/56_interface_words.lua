-- Part of the Krolmeister Project (2019-2026).
-- ── an interface thing's words ────────────────────────────────────────────
-- The typeface an interface thing's words are set in: the named one, or the interface's own if none is named.
local function interfaceFace(how)
    return fontNamed(how.name) or fontNamed("UIFont") or {}
end
-- How an interface thing's words are laid: on one line unless its font asks for them to be wrapped. (A label wider than
-- its place runs out of it on one line; the scripts that want wrapping ask for it by name.) (And a text box's words sit
-- half way down it unless told otherwise. Games 22 to 25 and 01R: a text box's words lie at the top
-- unless its font names `vertAlign`, as every interface thing's do.)
local function interfaceLay(how, kind)
    local lay = { wrap = how.wrap == true }
    if kind == "EditBox" and how.vertAlign == nil and not krol.feature.editBoxWordsTop then lay.vertAlign = "center" end
    -- (Games 22 to 25 and 01R: words with no `horzAlign` are centered across their place. Game 23's interface reads a
    -- thing's font starting from "center" and "top" (and no wrapping), with or without a font table; the caption box,
    -- which names none, centers its lines. A text box's words are always laid from the left: every one of the six
    -- interfaces of games 22 to 25, 01R and D01 sets the box's `horzAlign` to "left" before its font is read, whatever
    -- the script named.)
    if krol.feature.wordsCenteredAcross and kind ~= "EditBox" and how.horzAlign == nil then lay.horzAlign = "center" end
    return setmetatable(lay, { __index = how })
end
-- (Games 23, 24, 25 and 01R: every panel's things are drawn through the panel's own rectangle, its background's place
-- on the screen, the things moved by its scroll. A picture or a filled rectangle is drawn only when wholly within it; a
-- thing's words are drawn piece by piece (a run of a line), each piece wholly within drawn, one above the rectangle's
-- top passed over, and at the first other piece the rest of that thing's words are not drawn. Set for each thing as it
-- is drawn: { rect = the panel's rectangle, stopped }.)
KrolBoot.panelClip = nil
-- (A piece of words in its own box: whether it is drawn, by `KrolBoot.panelClip`.)
function KrolBoot.pieceInClip(box)
    local cl = KrolBoot.panelClip
    if not cl then return true end
    if cl.stopped then return false end
    local r = cl.rect
    if box.left >= r.left and box.top >= r.top and box.right <= r.right and box.bottom <= r.bottom then return true end
    if box.top < r.top or box.right <= box.left or box.bottom <= box.top then return false end
    cl.stopped = true
    return false
end
-- (A filled rectangle of an interface thing, by `KrolBoot.panelClip`.)
function KrolBoot.thingFill(l, t, r, b, red, green, blue, a)
    local cl = KrolBoot.panelClip
    if cl and not (l >= cl.rect.left and t >= cl.rect.top and r <= cl.rect.right and b <= cl.rect.bottom) then return end
    krol.fill(l, t, r, b, red, green, blue, a)
end
local function textIn(text, f, bold, color, o, how, fade, box)
    if KrolBoot.panelClip and not KrolBoot.pieceInClip(box or o) then return end
    f = f or {}
    local name = string.lower(f.winName or "")
    -- The family the game names, and its style (see fonts.h for what stands in for each).
    local kind = "verdana"
    for _, family in ipairs({ "courier", "tahoma", "arial", "lucida handwriting" }) do
        if string.find(name, family, 1, true) then kind = family end
    end
    bold = f.weight == "bold" or bold or string.find(name, "bold", 1, true)
    local italic = string.find(name, "italic", 1, true) or string.find(name, "oblique", 1, true)
    if bold and italic then kind = kind .. "-bolditalic" elseif bold then kind = kind .. "-bold" elseif italic then kind = kind .. "-italic" end
    krol.text_draw(text, kind, KrolBoot.fontSize(f), o.left, o.top, o.right, o.bottom,
                   aligns[how.horzAlign] or -1, aligns[how.vertAlign] or -1, how.wrap ~= false,
                   (color and color.a or 255) * (fade or 255) / 255, color and color.r or 255, color and color.g or 255, color and color.b or 255)
end

-- The words to show: looked up in the game's table if they are a name in it, with its marks taken out.
function words(text, auto)
    if text == nil then return nil, nil end
    text = tostring(text)
    if auto and Autotext[text] ~= nil then text = tostring(Autotext[text]) end
    -- (Games 22 to 25, 01R and D01, in all six interfaces: a mark is known by its first letter, whatever
    -- its capital; one whose letter is a, d, g, k, m, q, v, x, y or z makes the whole text fail, and nothing is
    -- shown. Here, words in one face: <n> a line break, <t> a tab character, the other marks dropped (the faces,
    -- alignment and underlining are laid by `KrolBoot.markRuns`).)
    if krol.feature.marksByFirstLetter then
        for letter in string.gmatch(text, "<(%a)") do
            if string.find("adgkmqvxyz", string.lower(letter), 1, true) then return "", nil end
        end
        local mark = nil
        for n in string.gmatch(text, "<[cC](%d+)>") do mark = tonumber(n) end
        text = string.gsub(text, "<([^<>\n]-)>", function(body)
            local letter = string.lower(string.sub(body, 1, 1))
            if letter == "n" then return "\n" elseif letter == "t" then return "\t" end
            return ""
        end)
        return text, mark
    end
    local mark = nil
    for n in string.gmatch(text, "<c(%d+)>") do mark = tonumber(n) end
    text = string.gsub(string.gsub(text, "<n>", "\n"), "<[^<>\n]->", "")
    return text, mark
end

local function picture(overlay, o, tint)
    if type(overlay) ~= "table" or not overlay.ovl or overlay.ovl == "" then return end
    -- (The interface's pictures are looked for in the interface's own archive first: some share a name with a
    -- picture of the game's that is not the same picture.)
    local name = "pui_default:" .. overlay.ovl
    local s = overlay.source or emptyRect
    if tint and (tint.a or 255) <= 0 then return end
    -- (Game 22: within a scrolling panel a picture is drawn only when wholly within its window; see `drawsWhole`.)
    local whole = KrolBoot.wholeIn
    if whole and not (o.left >= whole.left and o.top >= whole.top and o.right <= whole.right and o.bottom <= whole.bottom) then return end
    local sameSize = s.right - s.left <= 0 or (s.right - s.left == o.right - o.left and s.bottom - s.top == o.bottom - o.top)
    if not tint and sameSize then
        krol.image_draw(name, s.left, s.top, s.right, s.bottom, o.left, o.top)
    else
        local right, bottom = o.right, o.bottom
        if s.right - s.left > 0 and (right <= o.left or bottom <= o.top) then right, bottom = o.left + s.right - s.left, o.top + s.bottom - s.top end
        if right <= o.left or bottom <= o.top then return end
        krol.image_draw_moved(name, s.left, s.top, s.right, s.bottom, o.left, o.top, right, bottom, 1, 0, 0, 1, 0, 0,
                              tint and tint.a or 255, tint and tint.r or 255, tint and tint.g or 255, tint and tint.b or 255)
    end
end

local function inRect(o, x, y) return o ~= nil and x >= o.left and x < o.right and y >= o.top and y < o.bottom end

-- (Games 22 to 25 and 01R: an interface thing's words drawn part by part, each part in the color its mark names, and
-- each color moving toward the one for the pointer being over the thing, and back, over a moment.
-- - The parts: the words are cut at each color mark, and each part is drawn below the one before. The game joins a
--   conversation's lines with a line break and starts each with its speaker's mark, so the other person's line is
--   yellow and Nancy's next to it blue. That a mark always begins a line is ours; every mark in the game's own text
--   does.
-- - The colors: a mark names a row of the game's color table, which gives a color for each of a control's states
--   (normal, pointer over, pressed, disabled); the original's interface looks colors up by row and state
--   (`GetFontColor`). Unmarked words take the thing's own `fontStates`.
-- - The fade: a reply in a conversation lights under the pointer, fading in and out. In the interfaces of games 22 to
--   25 and 01R and D01, each frame the color closes
--   1 - r ^ (30 x the frame's seconds) of the way to the state's color: r 0.7 in games 22 and D01; 0.75, and 0.25
--   while pressed, in games 23, 24, 25 and 01R. The other engines fade evenly over a fifth of a
--   second.)
-- (Games 22 to 25, 01R and D01, in all six interfaces: a text's marks, each known by its first letter whatever
-- its capital. <cN> ends the run so far and goes on in color N; <fN> ends it and goes on in face 2N of the interface's
-- list, <bN> in face 2N + 1, the bold of N (games 22 and D01; in 23, 24, 25 and 01R <b> ends the run and what follows
-- is bold); <jX> ends it, and the lines from there are centered for c, to the right for r, else to the left; <t> is a
-- tab character, <n> a line break; <u> ends the run and turns a state over, taken as underlining. The list's face 2N is
-- taken as the font table's N, and how a bold of 23 to 01R is turned off is left. Each run:
-- its text, color mark, face number, bold, alignment and underlining.)
function KrolBoot.markRuns(text, keepBreaks)
    local out, buf = {}, {}
    local now = { mark = nil, font = nil, bold = nil, align = nil, under = false }
    local boldKeepsFace = krol.feature.boldMarkKeepsFace
    local function close()
        local s = table.concat(buf)
        buf = {}
        if s ~= "" then out[#out + 1] = { text = s, mark = now.mark, font = now.font, bold = now.bold, align = now.align, under = now.under } end
    end
    local at = 1
    while true do
        local s, e, body = string.find(text, "<([^<>\n]-)>", at)
        buf[#buf + 1] = string.sub(text, at, (s or (#text + 1)) - 1)
        if not s then break end
        local letter, rest = string.lower(string.sub(body, 1, 1)), string.sub(body, 2)
        if letter == "n" then
            buf[#buf + 1] = "\n"
        elseif letter == "t" then
            buf[#buf + 1] = "\t"
        elseif letter == "c" and tonumber(rest) then
            close()
            now.mark = tonumber(rest)
        elseif letter == "f" then
            close()
            now.font, now.bold = math.floor(tonumber(rest) or 0), false
        elseif letter == "b" then
            close()
            if boldKeepsFace then now.bold = true else now.font, now.bold = math.floor(tonumber(rest) or 0), true end
        elseif letter == "j" then
            close()
            local x = string.lower(string.sub(rest, 1, 1))
            now.align = x == "c" and "center" or x == "r" and "right" or "left"
        elseif letter == "u" then
            close()
            now.under = not now.under
        end
        at = e + 1
    end
    close()
    -- (A part's line break before the next part's mark is the break between the two lines, not an empty line. Laid in
    -- line, see `inline`, the break is kept as it stands.)
    if not keepBreaks then
        for i = 1, #out - 1 do out[i].text = string.gsub(out[i].text, "\n$", "") end
    end
    local kept = {}
    for _, r in ipairs(out) do if r.text ~= "" then kept[#kept + 1] = r end end
    return kept
end
-- (Whether any run names a face, bold, an alignment or underlining: such a text is laid run by run.)
function KrolBoot.styledRuns(parts)
    for _, p in ipairs(parts) do
        if p.font ~= nil or p.bold ~= nil or p.align ~= nil or p.under then return true end
    end
    return false
end
do
    local fadeSeconds = 0.2
    local function runs(text, auto, keepBreaks)
        if text == nil then return {} end
        text = tostring(text)
        if auto and Autotext[text] ~= nil then text = tostring(Autotext[text]) end
        if krol.feature.marksByFirstLetter and words(text, false) == "" then return {} end
        if krol.feature.marksByFirstLetter then return KrolBoot.markRuns(text, keepBreaks) end
        local out, mark, at = {}, nil, 1
        while true do
            local s, e, n = string.find(text, "<c(%d+)>", at)
            local part = string.sub(text, at, (s or 0) - 1)
            if s == nil then part = string.sub(text, at) end
            if part ~= "" then out[#out + 1] = { text = part, mark = mark } end
            if not s then break end
            mark, at = tonumber(n), e + 1
        end
        for _, r in ipairs(out) do
            r.text = string.gsub(string.gsub(r.text, "<n>", "\n"), "<[^<>\n]->", "")
        end
        -- (A part's line break before the next part's mark is the break between the two lines, not an empty line.
        -- Laid in line, see `inline`, the break is kept as it stands.)
        if not keepBreaks then
            for i = 1, #out - 1 do out[i].text = string.gsub(out[i].text, "\n$", "") end
        end
        local kept = {}
        for _, r in ipairs(out) do if r.text ~= "" then kept[#kept + 1] = r end end
        return kept
    end
    KrolBoot.textRuns = runs
    -- (Games 22 to 25, 01R and D01, in game 22's and the first Dossier game's interfaces: a color mark closes the run
    -- so far, and the next run goes on from where it ended on the same line; a line breaks only at <n> or where the
    -- words wrap.
    -- The runs are laid here word by word: a word that would pass the right edge, not the first on its line, begins the
    -- next line; the line's height is the face's. Game 22's interface lays a run a letter at a time, measuring the run
    -- so far, and on passing the edge breaks after the last space, hyphen or line end it met; a space, a hyphen, CR and
    -- LF are its break letters. The measure is d3dx9_33's: a word wider than its rectangle is broken inside, so it
    -- passes the edge too, and a line's trailing blanks are given no width. Game 22's interface stops laying once a
    -- word with no break letter before it since the last piece passes the edge (see `stopsAtLongWord` below); the
    -- others go on.) (Games 22 to 25, 01R and D01, in their interfaces: a run naming a face is set in it, and a line
    -- grows to the tallest face on it; a run's alignment holds for the lines from there.
    -- A run in a smaller face sits in its own rectangle by the vertical alignment (see below). The interface expands
    -- no tab: a tab is the face's own glyph.)
    function KrolBoot.inlineDraw(parts, f, bold, o, how, colorOf, fade)
        local function faceOf(p)
            local pf = (p.font ~= nil and fonts[p.font]) or f
            local pb = bold
            if p.bold ~= nil then pb = p.bold end
            return pf, pb
        end
        local function wide(s, kind, size)
            if s == "" then return 0 end
            local _, w = krol.text_measure(s, kind, size, 100000, false)
            return w or 0
        end
        local width = math.max(o.right - o.left, 8)
        local wrap = how.wrap ~= false
        local align = nil
        local lines = {}
        local function newLine(tall)
            local ln = { items = {}, width = 0, align = align, tall = tall }
            lines[#lines + 1] = ln
            return ln
        end
        local line, x = newLine(nil), 0
        local pendingSpace = 0
        -- (The run whose space was laid last: a run's piece begins at the pen, its own leading spaces in it.)
        local spaceRun = nil
        -- (Game 22: the text laid since the last piece was put down (a run's start, a line's start) holds a break
        -- letter or not; a word passing the edge with none before it there ends the laying: the pieces put down before
        -- it are drawn and nothing after.)
        local stopsAtLongWord = krol.feature.wrapStopsAtLongWord
        -- (Games 23, 24, 25 and 01R, and the first Dossier game in game 19's interface: the interface keeps the place
        -- of the last break letter it met anywhere in the text (a run's start does not move it; at the text's start it
        -- is the first letter, and in the first Dossier game's nothing). A word passing the edge with no break letter
        -- before it since the last piece cuts nothing, begins a new line, and the laying goes back to just after that
        -- place: the text between it and the word, put down already on the line before, is laid again on the new line,
        -- the runs' marks with it. In the first Dossier game, with no break letter met yet, its interface reads from
        -- nothing and the game fails; in the others the same going back a second time with nothing new never ends. No
        -- text these games ship reaches either end in released play: every stretch of letters with no break letter in
        -- it fits its box. Krolmeister ends the laying in both, the words before drawn, as a safety.)
        local goesBack = krol.feature.wrapGoesBack
        local breakSince, stopped = false, false
        local mark, lastBack = { pi = 1, at = 1, start = true }, nil
        local p, color, pf, pb, kind, size, tall, space
        local function enter(q)
            p = q
            color = colorOf(q)
            pf, pb = faceOf(q)
            kind, size = faceKind(pf, pb), KrolBoot.fontSize(pf)
            tall = krol.text_measure("Ag", kind, size, 100000, false) or size
            space = math.max(0, wide("a a", kind, size) - wide("aa", kind, size))
            if q.align ~= align then
                align = q.align
                if #line.items == 0 then line.align = align end
            end
            if line.tall == nil then line.tall = tall end
        end
        local pi, at = 1, 1
        if parts[1] then enter(parts[1]) end
        while not stopped and pi <= #parts do
            local text = p.text
            if at > #text then
                pi, at = pi + 1, 1
                breakSince = false
                if parts[pi] then enter(parts[pi]) end
            else
                local ch = string.sub(text, at, at)
                -- (A `<n>`, in the interface of games 23, 24, 25 and 01R and the first Dossier game's (game 19's):
                -- the text so far put down, a new line begun at the box's left, and the last break letter's place
                -- kept as it was, so a later going back reaches before the line end. A raw line feed, a break letter
                -- there, is laid here as `<n>`: no text these games lay holds one.)
                if ch == "\n" then
                    line = newLine(tall)
                    x, pendingSpace, at = 0, 0, at + 1
                    breakSince = false
                elseif ch == " " then
                    pendingSpace = pendingSpace + space
                    spaceRun = p
                    mark = { pi = pi, at = at }
                    at = at + 1
                    breakSince = true
                else
                    -- (A hyphen ends a word too, the line free to break after it, as the interfaces' break test does.)
                    local e = string.find(text, "[ \n%-]", at) or (#text + 1)
                    if string.sub(text, e, e) == "-" then e = e + 1 end
                    local word = string.sub(text, at, e - 1)
                    local ww = wide(word, kind, size)
                    local passes = wrap and ((x == 0 and ww > width) or (x > 0 and x + pendingSpace + ww > width))
                    if goesBack and passes and x > 0 and breakSince then
                        line = newLine(tall)
                        x, pendingSpace = 0, 0
                        breakSince = false
                        passes = ww > width
                    end
                    if stopsAtLongWord and wrap and ((x == 0 and ww > width) or (x > 0 and x + pendingSpace + ww > width and not breakSince)) then
                        stopped = true
                    elseif goesBack and passes then
                        if (krol.feature.wrapStopsBeforeFirstBreak and mark.start) or (lastBack and lastBack.pi == mark.pi and lastBack.at == mark.at) then
                            stopped = true
                        else
                            lastBack = mark
                            line = newLine(tall)
                            x, pendingSpace = 0, 0
                            breakSince = false
                            pi, at = mark.pi, mark.at + 1
                            enter(parts[pi])
                        end
                    else
                        if wrap and x > 0 and x + pendingSpace + ww > width then
                            line = newLine(tall)
                            x, pendingSpace = 0, 0
                            breakSince = false
                            if stopsAtLongWord and ww > width then stopped = true end
                        end
                        if not stopped then
                            if string.sub(word, -1) == "-" then
                                breakSince = true
                                mark = { pi = pi, at = e - 1 }
                            end
                            local pen = (spaceRun == p) and x or (x + (x > 0 and pendingSpace or 0))
                            x = x + (x > 0 and pendingSpace or 0)
                            pendingSpace = 0
                            if #line.items == 0 then line.tall = tall else line.tall = math.max(line.tall or tall, tall) end
                            line.items[#line.items + 1] = { text = word, x = x, w = ww, color = color, f = pf, bold = pb, tall = tall, under = p.under,
                                                            runTall = line.tall, run = p, pen = pen }
                            x = x + ww
                            line.width = x
                            at = e
                        end
                    end
                end
            end
        end
        local baseTall = krol.text_measure("Ag", faceKind(f, bold), KrolBoot.fontSize(f), 100000, false) or KrolBoot.fontSize(f)
        local total = 0
        for _, ln in ipairs(lines) do
            ln.tall = ln.tall or baseTall
            total = total + ln.tall
        end
        -- (Games 22 to 25, 01R and D01, in the interfaces of games 22 and 23 (24, 25, 01R and D01 sharing one): the
        -- whole laid text is placed down its box by the vertical alignment, the difference halved toward zero for
        -- "center"; then each run is drawn with that alignment again inside its own rectangle, from the line's top to
        -- the tallest face met on the line up to and including that run.)
        local function halfTowardZero(d) return d >= 0 and math.floor(d / 2) or -math.floor(-d / 2) end
        local top = o.top
        if how.vertAlign == "center" then top = o.top + halfTowardZero(o.bottom - o.top - total)
        elseif how.vertAlign == "bottom" then top = o.bottom - total end
        local plainLay = { horzAlign = "left", vertAlign = "top", wrap = false }
        local y = top
        for _, ln in ipairs(lines) do
            local left = o.left
            local a = ln.align or how.horzAlign
            if a == "center" then left = o.left + math.floor((width - ln.width) / 2)
            elseif a == "right" then left = o.right - ln.width end
            local shown = true
            for i, it in ipairs(ln.items) do
                local l = left + it.x
                local iy = y
                if how.vertAlign == "center" then iy = y + halfTowardZero((it.runTall or it.tall) - it.tall)
                elseif how.vertAlign == "bottom" then iy = y + (it.runTall or it.tall) - it.tall end
                -- (Games 23 to 01R, in their interface: each piece, a run's words on one line, drawn or not by its
                -- own box (from the pen where the run's part of the line began to its last word's end), its words and
                -- underline with it; see `KrolBoot.panelClip`.)
                if i == 1 or ln.items[i - 1].run ~= it.run then
                    local j = i
                    while ln.items[j + 1] and ln.items[j + 1].run == it.run do j = j + 1 end
                    local last = ln.items[j]
                    shown = KrolBoot.pieceInClip(Rect:New(left + (it.pen or it.x), iy, left + last.x + math.ceil(last.w), iy + math.ceil(it.tall)))
                end
                if shown then
                    textIn(it.text, it.f, it.bold, it.color, Rect:New(l, iy, l + math.ceil(it.w) + 2, iy + math.ceil(ln.tall) + 2), plainLay, fade,
                           Rect:New(l, iy, l + math.ceil(it.w), iy + math.ceil(it.tall)))
                end
                if shown and it.under and isValue(it.color) then
                    local c = it.color
                    -- (In game 22's and the first Dossier game's interfaces: a one-pixel line from the run's
                    -- rectangle's bottom left to its bottom right, the row just below the run's box. The other games
                    -- drawn here are taken as 22.)
                    local u = math.floor(iy + it.tall)
                    krol.fill(math.floor(l), u, math.ceil(l + it.w), u + 1, c.r or 255, c.g or 255, c.b or 255, (c.a or 255) * (fade or 255) / 255)
                end
            end
            y = y + ln.tall
        end
    end
    local function mix(a, b, t)
        if not isValue(b) or t <= 0 then return a end
        if not isValue(a) then return b end
        local function ch(k) return math.floor((a[k] or 255) + ((b[k] or 255) - (a[k] or 255)) * t + 0.5) end
        return Color:New(ch("a"), ch("r"), ch("g"), ch("b"))
    end
    function KrolBoot.markedTextDraw(w, c, text, how, at, px, py)
        local parts = runs(text, w.auto)
        if #parts == 0 then return end
        local states = type(c.fontStates) == "table" and c.fontStates or {}
        -- (Only a thing that can be clicked lights under the pointer.)
        local clickable = w.kind == "Button" or w.kind == "RadioButton" or w.kind == "CheckBox"
        local over = clickable and w.enabled and inRect(w.at or at, px, py) and not cheat.open
        -- (Games 22 to 25, 01R and D01, in their interfaces: the text's colors fade by 1 - r^(30 x the frame's
        -- seconds), r 0.7 in games 22 and D01 (and 19, 20 and 21), and in games 23, 24, 25 and 01R
        -- 0.75, 0.25 while pressed.)
        if krol.feature.textFadeByRate then
            local _, _, _, _, down = krol.pointer()
            local pressedRate = krol.feature.textFadePressedRate
            local rate = pressedRate and ((over and down) and 0.25 or 0.75) or 0.7
            local target = over and 1 or 0
            w.lit = (w.lit or 0) + (target - (w.lit or 0)) * (1 - rate ^ (30 * (KrolBoot.frameSeconds or (1 / 30))))
        elseif KrolBoot.forFramework ~= nil then
            -- (Games 26 to 32: no such interface is used and nothing fades; a state's color is taken at once.)
            w.lit = over and 1 or 0
        else
            local step = (KrolBoot.frameSeconds or (1 / 30)) / fadeSeconds
            w.lit = math.max(0, math.min(1, (w.lit or 0) + (over and step or -step)))
        end
        local f = interfaceFace(how) or {}
        local lay = interfaceLay(how, w.kind)
        local function colorOf(r)
            local row = r.mark ~= nil and colors[r.mark] or nil
            local normal = row and row.normal or states.normal
            local lit = row and (row.mouseOver or row.normal) or (states.mouseOver or states.normal)
            if not w.enabled then normal = row and row.disabled or states.disabled or normal end
            local color = mix(normal, lit, w.lit)
            if not isValue(color) then color = colors[0] and colors[0].normal end
            -- (Hidden and fading out: see `KrolBoot.hiddenFading`.)
            return KrolBoot.hideTint(w, color)
        end
        -- (Games 22 to 25 and 01R: the runs laid in line; see `KrolBoot.inlineDraw`.)
        -- (Games 22 to 25, 01R and D01: a text naming faces, alignment or underlining likewise.)
        -- (Games 23 to 01R: words whose place is not wholly within their panel's rectangle are laid in pieces so, to be
        -- drawn piece by piece; see `KrolBoot.panelClip`.)
        local cl = KrolBoot.panelClip
        local outsideClip = cl and not (at.left >= cl.rect.left and at.top >= cl.rect.top and at.right <= cl.rect.right and at.bottom <= cl.rect.bottom)
        if (krol.feature.colorRunsInline and #parts > 1) or outsideClip or (krol.feature.styledRunsInline and KrolBoot.styledRuns(parts)) then
            KrolBoot.inlineDraw(runs(text, w.auto, true), f, false, at, lay, colorOf, 255)
            return
        end
        local size, kind = KrolBoot.fontSize(f), faceKind(f, false)
        local width = math.max(at.right - at.left, 8)
        local tall, total = {}, 0
        for i, r in ipairs(parts) do
            tall[i] = krol.text_measure(r.text, kind, size, width, lay.wrap == true) or 0
            total = total + tall[i]
        end
        local top = at.top
        if lay.vertAlign == "center" then top = at.top + math.floor((at.bottom - at.top - total) / 2)
        elseif lay.vertAlign == "bottom" then top = at.bottom - total end
        if #parts == 1 then top = at.top end
        local partLay = setmetatable({ vertAlign = #parts == 1 and lay.vertAlign or "top" }, { __index = lay })
        for i, r in ipairs(parts) do
            local row = r.mark ~= nil and colors[r.mark] or nil
            local normal = row and row.normal or states.normal
            local lit = row and (row.mouseOver or row.normal) or (states.mouseOver or states.normal)
            if not w.enabled then normal = row and row.disabled or states.disabled or normal end
            local color = mix(normal, lit, w.lit)
            if not isValue(color) then color = colors[0] and colors[0].normal end
            local o = #parts == 1 and at or Rect:New(at.left, top, at.right, top + math.ceil(tall[i]))
            textIn(r.text, f, false, KrolBoot.hideTint(w, color), o, partLay, 255)
            top = top + tall[i]
        end
    end
end

