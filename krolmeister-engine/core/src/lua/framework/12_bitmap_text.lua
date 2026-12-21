-- Part of the Krolmeister Project (2019-2026).
-- ── text in the bitmap faces ──────────────────────────────────────────────────────────────────────────────
-- One drawer for every text of games 26 to 32 (a Text record, the edit box's output, the buttons' texts), as in game
-- 31. The tags are taken out first, their letters in any case: <f%i> the font, <c%i> the color (FontColorsInit's), each
-- number one or more figures held to 0..127, <b> </b> and <i> </i> the bold and italic faces, <hl> <hc> <hr> across (in
-- force from the paragraph whose first letter follows), <vt> <vc> <vb> down (one for the whole text, the last given),
-- <n> a line feed; the font 4 and the color 0 until a tag names others. A "<" that begins no tag of these is a letter;
-- any byte not from 0x80, a mark, a letter, a figure, a line feed, a tab or a space is dropped in silence. A font
-- number not loaded draws in font 4, a color number not given in color 0's. The letters are then cut into segments: a
-- run of spaces and tabs; a word, a run of letters, figures, marks or bytes from 0x80, ending just after a "-"; a line
-- feed ends a paragraph (so the segmenter's error line, its texts placed, is never met from a text). Each segment
-- measured from 0: at each letter its place kept, the segment's height the tallest face met, then the pen moved by the
-- pair kerning of the letter and the byte after it and the letter's xadvance (a tab 4 x the space's); its width the pen
-- at its end, its advance that plus the last letter's kerning once more. Lines are broken at drawing, by the
-- rectangle's width (none at 0 or less): a word, not the first on its line, whose width plus the line's pen reaches the
-- width begins the next line; spaces never break; a paragraph's end ends a line; a line as high as its tallest segment,
-- an empty one as the line before (0 for the first); empty lines at the end dropped. Down: top, round(middle - H / 2),
-- or bottom - H (H the lines' heights together; a rectangle of no height: top); across, per line of width w: left,
-- round(middle - w / 2) or right - w (a rectangle of no width: left); round = halves away from zero. Each letter's
-- quad at (its segment's place + its place in the segment + xoffset, the line's top + yoffset), no baseline, cut from
-- the face's picture, through the record's transform, in its color with each part times the record's modColor / 256, at
-- the record's own alpha.
do
    local faceNames = { [0] = "regular", "bold", "italic", "boldItalic" }
    -- (The tags as the original tries them, matched in the text made lower case; a number held to 0..127.)
    local function held(v) return math.min(127, tonumber(v) or 0) end
    local tags = {
        { "^<i>", function(s) s.italic = true end }, { "^</i>", function(s) s.italic = false end },
        { "^<b>", function(s) s.bold = true end }, { "^</b>", function(s) s.bold = false end },
        { "^<f(%d+)>", function(s, v) s.font = held(v) end }, { "^<c(%d+)>", function(s, v) s.color = held(v) end },
        { "^<v([tcb])>", function(s, v) s.v = v == "t" and 0 or v == "c" and 1 or 2 end },
        { "^<h([lcr])>", function(s, v) s.h = v == "l" and 0 or v == "c" and 1 or 2 end },
        { "^<n>", function(s) return 10 end },
    }
    local function kernOf(face)
        local k = rawget(face, "krolKern")
        if k == nil then
            k = {}
            for _, pair in ipairs(type(face.kerning) == "table" and face.kerning or {}) do
                local a, b = tonumber(pair.first), tonumber(pair.second)
                if a and b then k[a * 256 + b] = tonumber(pair.amount) or 0 end
            end
            face.krolKern = k
        end
        return k
    end
    local function advanceOf(face, c)
        if face == nil then return 0 end
        if c == 9 then
            local space = face[32]
            return 4 * (type(space) == "table" and tonumber(space.xadvance) or 0)
        end
        local letter = face[c]
        return type(letter) == "table" and tonumber(letter.xadvance) or 0
    end
    local function kerning(face, c, n)
        if face == nil or n == nil then return 0 end
        return kernOf(face)[c * 256 + n] or 0
    end
    local function wordByte(b) return b >= 0x80 or (b >= 33 and b <= 126) end
    -- (A byte the tag pass keeps: from 0x80, a mark, a letter or figure, a line feed, a tab or a space.)
    local function keptByte(b) return wordByte(b) or b == 10 or b == 9 or b == 32 end
    -- `KrolBoot.textLaid(text)`: the letters, segments and paragraphs of a text.
    function KrolBoot.textLaid(text)
        text = tostring(text or "")
        local lower = string.lower(text)
        local s = { font = 4, color = 0, bold = false, italic = false, h = 0, v = 0 }
        local letters = {}
        local at = 1
        local function letter(c)
            -- (A font number not loaded draws in font 4, its face as marked.)
            local font = KrolBoot.bitmapFonts[s.font] or KrolBoot.bitmapFonts[4]
            local face = font and font.faces[faceNames[(s.bold and 1 or 0) + (s.italic and 2 or 0)]] or nil
            letters[#letters + 1] = { c = c, face = face, color = s.color, h = s.h }
        end
        while at <= #text do
            local taken = false
            if string.byte(text, at) == 60 then
                for _, tag in ipairs(tags) do
                    local from, to, v = string.find(lower, tag[1], at)
                    if from then
                        local put = tag[2](s, v)
                        if put then letter(put) end
                        at, taken = to + 1, true
                        break
                    end
                end
            end
            if not taken then
                local c = string.byte(text, at)
                -- (Any other byte, a carriage return among them, is passed over in silence.)
                if keptByte(c) then letter(c) end
                at = at + 1
            end
        end
        local segs, paras = {}, {}
        local para = { first = 1, h = nil }
        local i = 1
        local function closePara(atLetter)
            para.last = #segs
            if para.h == nil then para.h = atLetter and atLetter.h or s.h end
            paras[#paras + 1] = para
            para = { first = #segs + 1, h = nil }
        end
        while i <= #letters do
            local b = letters[i].c
            if para.h == nil then para.h = letters[i].h end
            if b == 32 or b == 9 then
                local j = i
                while j + 1 <= #letters and (letters[j + 1].c == 32 or letters[j + 1].c == 9) do j = j + 1 end
                segs[#segs + 1] = { first = i, last = j, word = false }
                i = j + 1
            elseif wordByte(b) then
                local j = i
                while letters[j].c ~= 45 and j + 1 <= #letters and wordByte(letters[j + 1].c) do j = j + 1 end
                segs[#segs + 1] = { first = i, last = j, word = true }
                i = j + 1
            else
                closePara(letters[i])
                i = i + 1
            end
        end
        closePara(nil)
        for _, seg in ipairs(segs) do
            local pen, tall = 0, 0
            for k = seg.first, seg.last do
                local l = letters[k]
                local nextLetter = letters[k + 1]
                l.pen = pen
                tall = math.max(tall, l.face and tonumber(l.face.height) or 0)
                pen = krol.single(pen + kerning(l.face, l.c, nextLetter and nextLetter.c) + advanceOf(l.face, l.c))
                l.seg = seg
            end
            local last, after = letters[seg.last], letters[seg.last + 1]
            seg.width, seg.height = pen, tall
            seg.advance = krol.single(pen + kerning(last.face, last.c, after and after.c))
        end
        return { letters = letters, segs = segs, paras = paras, v = s.v }
    end
    -- `KrolBoot.textPlaced(laid, o)`: its lines in the rectangle `o`, each letter's place (`x` across, the line's
    -- `top`), and the bounds (the lines' extremes, rounded).
    function KrolBoot.textPlaced(laid, o)
        local round = function(v) return KrolBoot.roundHalfAway(v, true) end
        local limit = o.right - o.left
        if limit <= 0 then limit = math.huge end
        local lines = {}
        local function finish(line)
            if #line.segs == 0 then line.height = #lines > 0 and lines[#lines].height or 0 end
            lines[#lines + 1] = line
        end
        for _, para in ipairs(laid.paras) do
            local line = { segs = {}, height = 0, width = 0, h = para.h }
            local pen = 0
            for k = para.first, para.last do
                local seg = laid.segs[k]
                if #line.segs > 0 and seg.word and seg.width + pen >= limit then
                    finish(line)
                    line, pen = { segs = {}, height = 0, width = 0, h = para.h }, 0
                end
                line.segs[#line.segs + 1] = { seg = seg, x = pen }
                line.height = math.max(line.height, seg.height)
                line.width = seg.width + pen
                pen = krol.single(pen + seg.advance)
            end
            finish(line)
        end
        while #lines > 0 and #lines[#lines].segs == 0 do lines[#lines] = nil end
        local total = 0
        for _, line in ipairs(lines) do total = total + line.height end
        local v = (o.bottom - o.top == 0) and 0 or laid.v
        local y = v == 0 and o.top or v == 1 and round(o.top + 0.5 * (o.bottom - o.top) - 0.5 * total) or o.bottom - total
        local wide = o.right - o.left ~= 0
        local bounds = { left = nil, top = y, right = nil, bottom = y + total }
        for _, line in ipairs(lines) do
            local h = wide and line.h or 0
            line.x = h == 0 and o.left or h == 1 and round(o.left + 0.5 * (o.right - o.left) - 0.5 * line.width) or o.right - line.width
            line.top = y
            for _, placed in ipairs(line.segs) do
                for k = placed.seg.first, placed.seg.last do
                    local l = laid.letters[k]
                    l.x, l.top = line.x + placed.x + l.pen, y
                end
            end
            bounds.left = math.min(bounds.left or line.x, line.x)
            bounds.right = math.max(bounds.right or line.x + line.width, line.x + line.width)
            y = y + line.height
        end
        bounds.left, bounds.right = round(bounds.left or o.left), round(bounds.right or o.left)
        bounds.top, bounds.bottom = round(bounds.top), round(bounds.bottom)
        return lines, bounds
    end
    -- (The words a Text record shows: its text, looked up in the game's table (whatever its capitals) unless it says
    -- not to. A text not empty that is no key of the table shows the original's line saying so, the key filled in,
    -- drawn as any text; a package without that line shows the key itself.)
    local function shownText(r)
        local text = r.text
        if text == nil then return "" end
        text = tostring(text)
        if r.useAutotext ~= false and text ~= "" then
            local found = Autotext ~= nil and Autotext[text] or nil
            if found ~= nil then return tostring(found) end
            local missing = word("text", "autotext_missing", nil)
            if missing then return (string.gsub(missing, "%%s", function() return text end, 1)) end
        end
        return text
    end
    -- (A Text record's `bounds`, a field of its kind: the laid-out lines' extremes in its onScreen, rounded, as the
    -- placement keeps them. Worked out when read, from the text as it stands, since game 29's conversations (Convo_SC)
    -- and game 30's tablet read it right after setting a text. Every setter the layout rests on lays the text out again
    -- at once, and a text never laid out answers an empty rectangle.)
    function KrolBoot.textBounds(r)
        local o = r.onScreen
        if type(o) ~= "userdata" then return Rect:New(0, 0, 0, 0) end
        if next(KrolBoot.bitmapFonts) == nil then return Rect:New(o.left, o.top, o.left, o.top) end
        local text = shownText(r)
        if r.krolLaidFor ~= text then
            r.krolLaid, r.krolLaidFor = KrolBoot.textLaid(text), text
        end
        local _, b = KrolBoot.textPlaced(r.krolLaid, Rect:New(o.left, o.top, o.right, o.bottom))
        return Rect:New(b.left, b.top, b.right, b.bottom)
    end
    -- (A Text record's `renderStartIdx`, `renderLen` and `overrideFontColor`, as in games 26 and 31 (27 to 30 and 32
    -- name the same three): the letters drawn are those from renderStartIdx (0, the first, unless set), renderLen of
    -- them (-1, all to the end, unless set; 0 none), counted in the text's letters after its marks; each letter is
    -- drawn in the font color overrideFontColor names in place of its own mark's (none unless set). A start set is held
    -- to 0 .. the letters less one (0 with none), the length then held again; a length set below 0 (but -1) is 0,
    -- beyond the letters from the start those letters; overrideFontColor set to nil is none again, and reads back nil
    -- while none. Each setting takes Lua's whole-number check; a making table's value of another kind than a number is
    -- the original's field error. The letters are counted as the text stands at the setting; a text set later keeps the
    -- values as they are, its setter not holding them again.)
    local function letterCount(r)
        local text = shownText(r)
        if r.krolLaidFor ~= text then
            r.krolLaid, r.krolLaidFor = KrolBoot.textLaid(text), text
        end
        return #r.krolLaid.letters
    end
    local function holdLen(r, v)
        if v == -1 then return -1 end
        local room = letterCount(r) - (r.krolRenderStart or 0)
        if v < 0 then return 0 end
        return math.min(v, room)
    end
    function KrolBoot.textSet(r, k, v)
        if k == "overrideFontColor" then
            r.krolFontColor = v ~= nil and KrolBoot.luaInt(v, 3) or nil
            return
        end
        local n = KrolBoot.luaInt(v, 3)
        if k == "renderStartIdx" then
            r.krolRenderStart = math.max(0, math.min(n, math.max(letterCount(r) - 1, 0)))
            r.krolRenderLen = holdLen(r, r.krolRenderLen or -1)
        else
            r.krolRenderLen = holdLen(r, n)
        end
    end
    function KrolBoot.textField(r, k)
        if k == "renderStartIdx" then return r.krolRenderStart or 0 end
        if k == "renderLen" then return r.krolRenderLen or -1 end
        return r.krolFontColor
    end
    -- (At the making: the making table's three, those given, in the order start, length, color.)
    function KrolBoot.textMade(r)
        for _, k in ipairs({ "renderStartIdx", "renderLen", "overrideFontColor" }) do
            local v = rawget(r, k)
            rawset(r, k, nil)
            if v ~= nil then
                if type(v) ~= "number" then KrolBoot.scriptError(word("game-save", "field_type", "a field is of the wrong kind")) end
                KrolBoot.textSet(r, k, v)
            end
        end
    end
    local standIn = inner.draw.Text
    inner.draw.Text = function(r, u)
        if next(KrolBoot.bitmapFonts) == nil then return standIn(r, u) end
        local o = r.onScreen
        if type(o) ~= "userdata" then return end
        local text = shownText(r)
        if r.krolLaidFor ~= text then
            r.krolLaid, r.krolLaidFor = KrolBoot.textLaid(text), text
        end
        local laid = r.krolLaid
        -- (No scrolling offset: the originals' text record has none, see `work.Text`.)
        local lines = KrolBoot.textPlaced(laid, Rect:New(o.left, o.top, o.right, o.bottom))
        local m = isMatrix(r.transform) and r.transform or Matrix.identity
        local c = r.modColor
        local mr, mg, mb = 255, 255, 255
        if type(c) == "userdata" then mr, mg, mb = c.r or 255, c.g or 255, c.b or 255 end
        -- (Each letter's alpha is the record's own alone, round(alpha x 255) with halves away from zero: neither the
        -- font color's alpha nor modColor's plays a part.)
        local alpha = KrolBoot.roundHalfAway((tonumber(r.alpha) or 1) * 255)
        -- (The letters drawn and their color: see `KrolBoot.textSet`.)
        local from, count, override = r.krolRenderStart or 0, r.krolRenderLen or -1, r.krolFontColor
        if count == 0 then return end
        for _, line in ipairs(lines) do
            for _, placed in ipairs(line.segs) do
                for k = placed.seg.first, placed.seg.last do
                    local l = laid.letters[k]
                    local g = l.face and l.face[l.c]
                    local w, h = type(g) == "table" and tonumber(g.width) or 0, type(g) == "table" and tonumber(g.height) or 0
                    local inWindow = k - 1 >= from and (count == -1 or k - 1 < from + count)
                    if inWindow and w > 0 and h > 0 and type(l.face.ovl) == "string" then
                        -- (A color number not given draws in color 0's.)
                        local col = KrolBoot.fontColors[override or l.color]
                        if type(col) ~= "userdata" then col = KrolBoot.fontColors[0] end
                        local cr, cg, cb = 255, 255, 255
                        if type(col) == "userdata" then cr, cg, cb = col.r or 255, col.g or 255, col.b or 255 end
                        local x, y = l.x + (tonumber(g.xoffset) or 0), l.top + (tonumber(g.yoffset) or 0)
                        local gx, gy = tonumber(g.x) or 0, tonumber(g.y) or 0
                        krol.image_draw_moved(l.face.ovl, gx, gy, gx + w, gy + h, x, y, x + w, y + h, m.a, m.b, m.c, m.d, m.tx, m.ty,
                                              alpha, math.floor(cr * mr / 256), math.floor(cg * mg / 256),
                                              math.floor(cb * mb / 256))
                        -- (Counted as a letter drawn where the tools have the test count, krol.test_glyph.)
                        if krol.test_glyph then krol.test_glyph() end
                    end
                end
            end
        end
    end
end
-- `AutotextBoot:Load{ names }`: each text table run as games 22 to 25 and 01R run theirs.
AutotextBoot = {}
function AutotextBoot:Load(names)
    for _, name in ipairs(type(names) == "table" and names or {}) do krol.include(name, "", ownState()) end
end
-- `BuildNumberInit:Define(text)`: the game's build number.
BuildNumberInit = {}
function BuildNumberInit:Define(v) rawset(Game, "buildNumber", v) end
-- `EnvInit:Create{ CODE = "<scene>" or {fullName, sceneName} }`: a place's scene given as a text is kept as a table
-- naming that scene, beside the table form the prelude keeps; the main stream's place drives the places' stream
-- (`KrolBoot.sceneBegun` in prelude/65_place_music.lua).
do
    local rawEnv = EnvInit.Create
    EnvInit.Create = function(self, config)
        rawEnv(self, config)
        for name, place in pairs(type(config) == "table" and config or {}) do
            if type(place) == "string" then KrolBoot.places[name] = { sceneName = place } end
        end
    end
end

