-- Part of the Krolmeister Project (2019-2026).
-- ── drawing pictures, text and shapes ─────────────────────────────────────
local function drawPicture(name, s, o, m, c)
    if getmetatable(m) ~= Matrix then m = Matrix.identity end
    if not isValue(c) then c = nil end
    local sameSize = s.right - s.left <= 0 or (s.right - s.left == o.right - o.left and s.bottom - s.top == o.bottom - o.top)
    if c == nil and sameSize and onlyMoved(m) then
        krol.image_draw(name, s.left, s.top, s.right, s.bottom, o.left + m.tx, o.top + m.ty)
        return
    end
    -- (With no source given, the rectangle on the screen may still be only a place: the picture keeps its own size
    -- then.)
    if s.right - s.left <= 0 and (o.right <= o.left or o.bottom <= o.top) then return end
    krol.image_draw_moved(name, s.left, s.top, s.right, s.bottom, o.left, o.top, o.right, o.bottom,
                          m.a, m.b, m.c, m.d, m.tx, m.ty, c and c.a or 255, c and c.r or 255, c and c.g or 255, c and c.b or 255)
end

-- (Games 30 to 32: an overlay that names a film, a name ending "_BG", "_ANIM" or "_CNV" in any capitals, shows the
-- film's first frame; this gives that picture's name, nil for any other name.)
function KrolBoot.overlayFilm(name)
    if not krol.feature.overlayFilmFirstFrame or type(name) ~= "string" then return nil end
    local lower = name:lower()
    if lower:sub(-3) ~= "_bg" and lower:sub(-5) ~= "_anim" and lower:sub(-4) ~= "_cnv" then return nil end
    return krol.film_picture(name)
end

function draw.Overlay(r)
    if not r.ovl or not r.onScreen then return end
    local ovl = KrolBoot.overlayFilm(r.ovl) or r.ovl
    local o = r.onScreen
    if type(o) == "table" and not isValue(o) and o.right == nil then
        -- (A table of places, the picture drawn at each: the later games mark several choices with one overlay so,
        -- the picture match's ticks and the arcade's letter highlights among them, kept by key. The table keeps a
        -- place of no size under `__NULL` so that it is never empty; it draws nothing. Before, drawing stopped
        -- on such an overlay and the marks never showed.)
        for k, place in pairs(o) do
            if isValue(place) and place.right ~= nil and place.right > place.left and place.bottom > place.top then
                local s = r.source
                if type(s) == "table" and not isValue(s) and s.right == nil then s = s[k] end
                drawPicture(ovl, s or emptyRect, place, r.transform, r.modColor)
            end
        end
        return
    end
    drawPicture(ovl, r.source or emptyRect, r.onScreen, r.transform, r.modColor)
end

-- A scene's summary may name a background picture, which lies behind everything.
function draw.AnimOverlay(r)
    if not r.ovl or not r.onScreen or not r.frame then return end
    local source = r.sources[r.frame + 1 - stripBase]
    if not isValue(source) then return end
    if r.done and not r.loop and not r.pauseOnLastFrame then return end
    drawPicture(r.ovl, source, r.onScreen, r.transform, r.modColor)
end

-- (Games 22 to 25 and 01R, as game 22 does: a summary's background is always opened as a film, never looked for as a
-- picture; one that cannot be opened stops the original. The film is opened in the summary's
-- own start, on its first active frame before the record's script `RunOnce` (see `workStream`). The rest of that start,
-- the place, is worked as the scene is made: see `KrolBoot.sceneBegun`.)
function KrolBoot.summaryOpen(r)
    if type(r.bg) ~= "string" or r.bg == "" or r.bgNone then return false end
    if r.bgMovie == nil and (krol.feature.summaryBackgroundFilm or not krol.has(r.bg)) then
        -- Not a picture: a movie then, played round and round.
        r.bgMovie, r.bgFrames, r.bgFrameMs, r.bgWidth, r.bgHeight = krol.movie_open(r.bg)
        if not r.bgMovie then
            r.bgNone = true
            note("no background named " .. r.bg)
            return false
        end
    end
    return true
end
-- (Games 22 to 25 and 01R: a summary given `facade` true takes, in its own start, a picture of the
-- scene as the last frame showed it, and draws that, at the scene's own place with its transform and color, in place of
-- its background film (which is still opened). The picture is one for the whole game: each facade summary's start takes
-- it afresh, letting the one before go, and every facade summary draws the latest. The 362 shipped scripts that set it
-- give no background: they are scenes passed through on the way to another (a conversation's end, a place's entrance),
-- so the scene before stays on the screen while they decide.
-- The shot holds the scene alone, not the interface the original's frame may have had over it.)
function KrolBoot.facadeTake()
    if KrolBoot.facadeShot then krol.capture_drop(KrolBoot.facadeShot) end
    KrolBoot.facadeShot = krol.capture_last_scene and krol.capture_last_scene() or nil
end
function KrolBoot.kindStart.Summary(u, r)
    r.kindBegun = true
    KrolBoot.summaryOpen(r)
    if krol.feature.summaryFacade and r.facade == true then KrolBoot.facadeTake() end
end
function draw.Summary(r)
    if krol.feature.summaryFacade and r.facade == true then
        if KrolBoot.facadeShot then
            local m = r.transform
            if getmetatable(m) ~= Matrix then m = Matrix.identity end
            drawPicture(KrolBoot.facadeShot, emptyRect, Viewport.size, m, r.modColor)
        end
        return
    end
    if not KrolBoot.summaryOpen(r) then return end
    local o = r.onScreen or Rect:New(0, 0, 0, 0)
    local m = r.transform
    if getmetatable(m) ~= Matrix then m = Matrix.identity end
    if r.bgMovie then
        local frame = math.floor(Scene.time * 1000 / r.bgFrameMs) % r.bgFrames
        -- (Games 20 to 25, 01R and the second Dossier game: every background is a film, of one frame but for a node's, whose frames are its
        -- facings;
        -- a node's is shown at the frame its stream is turned to: see the node's turning in `krol_tick`. Game 19 the
        -- same, and games 26 to 32: the summary opens its background as a film set at its facing.)
        if krol.feature.summaryFrameByFacing and r.krolStream then frame = (r.krolStream.frame or 0) % r.bgFrames end
        r.bgFrame = frame
        -- (With no place given, it lies at the top left corner at its own size.)
        if o.right <= o.left then o = Rect:New(o.left, o.top, o.left + (r.bgWidth or 0), o.top + (r.bgHeight or 0)) end
        if onlyMoved(m) then
            krol.movie_draw(r.bgMovie, frame, o.left + m.tx, o.top + m.ty, o.right + m.tx, o.bottom + m.ty)
        else
            krol.movie_draw(r.bgMovie, frame, o.left, o.top, o.right, o.bottom, m.a, m.b, m.c, m.d, m.tx, m.ty, 255, 255, 255, 255)
        end
    elseif o.right <= o.left then
        krol.image_draw(r.bg, 0, 0, 0, 0, o.left + m.tx, o.top + m.ty)
    else
        drawPicture(r.bg, r.source or emptyRect, o, m, r.modColor)
    end
end

-- Text: its words (or the name of words in the game's table), a typeface and a color by number, and how it sits in its
-- rectangle. In the words, <n> starts a new line and <cN> changes to color N (only the first is heeded so far: the
-- whole text takes it); other marks in angle brackets are dropped. Text that moves: a text record with a speed up or
-- down (so much a second; less than zero is upward) is moved by it every frame, and is done once it has gone wholly
-- past the end it was moving toward. As in the original. The credits are one long text moved so. (How the original
-- measures "wholly past" is known only in outline; here it is the text's own height above the rectangle's top, or the
-- rectangle's height below it.) The typeface of a text record: the one it numbers, or the interface's own if it
-- numbers none. (The player's name on the main menu, a text that numbers no typeface, is in the interface's bold 14,
-- not in the list's first face.)
local function textFace(r)
    if r.fontNum ~= nil and fonts[r.fontNum] then return fonts[r.fontNum] end
    return fontNamed("UIFont") or fonts[1] or {}
end
-- (Games 22 to 25, 01R and D01: a text record whose words are a name its
-- game's text table lacks shows the game's missing-text form with the name filled in (packager rule "text"); where a
-- package lacks the rule, the name itself.)
function KrolBoot.recordText(r)
    local text = r.text
    if text ~= nil and krol.feature.missingTextForm and r.useAutotext ~= false and Autotext[tostring(text)] == nil then
        local w = krol.program_text("text", "autotext_missing")
        if w ~= nil and w ~= "" then return (string.gsub(w, "%%s", function() return tostring(text) end, 1)) end
    end
    return text
end

function work.Text(u, r, dt)
    local speed = tonumber(r.yVelocity) or 0
    -- (Games 22 to 25 and 01R, and games 19, 20 and 21 and the Dossier games: the same move and end tests,
    -- a text standing still tested too.)
    local standingTested = krol.feature.textStandingTested
    -- (Games 26 to 32: the text record has no `yVelocity` and no `yOffset`; a text never scrolls and is never done by
    -- moving.)
    if KrolBoot.forFramework ~= nil then return end
    if (speed == 0 and not standingTested) or not r.krolActive or r.done or not r.onScreen then return end
    r.yOffset = (tonumber(r.yOffset) or 0) + speed * dt / 1000
    local o = r.onScreen
    local tallOf = function()
        if r.textTall == nil or r.textFor ~= r.text then
            local text = words(KrolBoot.recordText(r), r.useAutotext ~= false)
            local f = textFace(r) or {}
            local how = type(r.font) == "table" and r.font or {}
            r.textTall = (text and text ~= "") and krol.text_measure(text, faceKind(f, r.bold), KrolBoot.fontSize(f), math.max(o.right - o.left, 8), how.wrap ~= false) or 0
            r.textFor = r.text
        end
        return r.textTall
    end
    -- (Moving up or standing, done once the offset and the words' height are below 0; moving down or standing, once the
    -- offset passes the rectangle's height. The originals keep the offset and speed negated.)
    if standingTested then
        if speed <= 0 and r.yOffset + tallOf() < 0 then r.done = true end
        if speed >= 0 and r.yOffset > o.bottom - o.top then r.done = true end
        return
    end
    -- (Any other engine's ends.)
    if speed > 0 then
        if r.yOffset > o.bottom - o.top then r.done = true end
    else
        if r.textTall == nil or r.textFor ~= r.text then
            local text = words(r.text, r.useAutotext ~= false)
            local f = textFace(r) or {}
            local how = type(r.font) == "table" and r.font or {}
            r.textTall = (text and text ~= "") and krol.text_measure(text, faceKind(f, r.bold), KrolBoot.fontSize(f), math.max(o.right - o.left, 8), how.wrap ~= false) or 0
            r.textFor = r.text
        end
        if o.top + r.yOffset + r.textTall < 0 then r.done = true end
    end
end

function draw.Text(r)
    if not r.onScreen then return end
    -- (Its words are a name in the game's table unless it says they are not.)
    local name = KrolBoot.recordText(r)
    local text, mark = words(name, r.useAutotext ~= false)
    local empty = text == nil or text == ""
    local backed = krol.feature.textBackBox and r.useBackground == true
    if empty and not backed then return end
    -- (A text made not to show all at once shows as many characters as it has been told to reveal.)
    if r.revealAll == false and not empty then text = string.sub(text, 1, r.revealed or 0) end
    local color = colors[mark or r.fontColor or 0]
    local o = r.onScreen
    -- (Games 22 to 25 and 01R: a text's place is carried by its transform, so one hanging on a transformer goes where
    -- the transformer puts it, as its pictures do; its letters keep their size.)
    if krol.feature.textFollowsTransform and getmetatable(r.transform) == Matrix and r.transform ~= Matrix.identity then
        local m = r.transform
        o = Rect:New(o.left * m.a + o.top * m.c + m.tx, o.left * m.b + o.top * m.d + m.ty,
                     o.right * m.a + o.bottom * m.c + m.tx, o.right * m.b + o.bottom * m.d + m.ty)
    end
    local dy = tonumber(r.yOffset) or 0
    -- (Games 22 to 25 and 01R, as game 22 does: a text given `useBackground` true is drawn on a box from 4 left of its
    -- place and 1 above to 2 beyond its words' width and height, filled in its `bg` color (255/16/53/60 when not given)
    -- as two triangles, with a line round it in its `frame` color (white when not given), a closed strip through the
    -- box's four corners as pixel middles, so on the box's edge points both ends included; the words over both; the
    -- box's colors take no part of the record's own. The box is laid at each setting of the words and drawn whatever
    -- they are: for none, no width (the laid lines are emptied first), and the height of the last words the
    -- text had laid (none since it was made: no height), as the original's layout leaves its box untouched for empty
    -- words. Only game 22's TOOLTIP_SC gives one, a script nothing begins.) (Games 19, 20, 21 and both Dossier games:
    -- the same box, line, colors and `bg` and `frame` fields; two of game 19's scripts' texts give one, false. Its
    -- making's error: see `AR.Text`.)
    if backed then
        local f = textFace(r) or {}
        local tall, wide = r.backTall or 0, 0
        if not empty then
            tall, wide = krol.text_measure(text, faceKind(f, r.bold), KrolBoot.fontSize(f), 100000, false)
            r.backTall = tall
        end
        local l, t = o.left, o.top
        local br, bb = l + math.floor((wide or 0) + 0.5) + 2, t + math.floor((tall or 0) + 0.5) + 2
        KrolBoot.backBox(l - 4, t - 1, br, bb, isValue(r.bg) and r.bg or { r = 16, g = 53, b = 60, a = 255 })
        KrolBoot.backLine(l - 4, t - 1, br, bb, isValue(r.frame) and r.frame or { r = 255, g = 255, b = 255, a = 255 })
    end
    if empty then return end
    -- (Words in more than one color are drawn part by part, each part in its mark's color and below the one
    -- before: the first Dossier game has one such line, three people talking over each other, each in their own
    -- color, which drawn in the last mark's color all showed as the last speaker's. See `KrolBoot.markedTextDraw`.)
    local parts = r.revealAll ~= false and KrolBoot.textRuns(name, r.useAutotext ~= false) or {}
    local distinct = {}
    for _, p in ipairs(parts) do distinct[p.mark or -1] = true end
    if (next(distinct) ~= nil and next(distinct, next(distinct)) ~= nil) or (krol.feature.textRunsInline and KrolBoot.styledRuns(parts)) then
        local how = type(r.font) == "table" and r.font or {}
        local f = textFace(r) or {}
        -- (Games 22 to 25, 01R and D01: the runs laid in line, each in its mark's color; see `KrolBoot.inlineDraw`.)
        if krol.feature.textRunsInline then
            KrolBoot.inlineDraw(KrolBoot.textRuns(name, r.useAutotext ~= false, true), f, r.bold, Rect:New(o.left, o.top + dy, o.right, o.bottom + dy), how,
                function(p)
                    local c = colors[p.mark or r.fontColor or 0]
                    return c and c.normal
                end, isValue(r.modColor) and r.modColor.a or 255)
            return
        end
        local size, kind = KrolBoot.fontSize(f), faceKind(f, r.bold)
        local width = math.max(o.right - o.left, 8)
        local tall, total = {}, 0
        for i, p in ipairs(parts) do
            tall[i] = krol.text_measure(p.text, kind, size, width, how.wrap ~= false) or 0
            total = total + tall[i]
        end
        local top = o.top + dy
        if how.vertAlign == "center" then top = top + math.floor((o.bottom - o.top - total) / 2)
        elseif how.vertAlign == "bottom" then top = o.bottom + dy - total end
        local partHow = setmetatable({ vertAlign = "top" }, { __index = how })
        for i, p in ipairs(parts) do
            local c = colors[p.mark or r.fontColor or 0]
            textIn(p.text, f, r.bold, c and c.normal, Rect:New(o.left, top, o.right, top + math.ceil(tall[i])), partHow,
                   isValue(r.modColor) and r.modColor.a or 255)
            top = top + tall[i]
        end
        return
    end
    textIn(text, textFace(r), r.bold, color and color.normal, Rect:New(o.left, o.top + dy, o.right, o.bottom + dy),
           type(r.font) == "table" and r.font or {}, isValue(r.modColor) and r.modColor.a or 255)
end

-- A scripted record may draw for itself, at its depth.
Draw = {}
-- (Games 24 and 25, as the original does: an overlay record's picture drawn at once, `Draw:OVL{ar = ...}`, with its own
-- source, place, transform and color unless others are given. A transform given is followed by the record's parent
-- transform (the original's GetParentTransform: here the matrix of the transformer it hangs on, none if it
-- hangs on none). Game 25 holds the same call; no other game has `Draw:OVL` (games 22, 23 and 01R draw
-- triangles, circles and lines only; 26 to 32 have no such table), so there it is nil.)
function Draw:OVL(t)
    if type(t) ~= "table" or t.ar == nil then error("Draw:OVL needs an overlay record as its ar", 2) end
    local r = krol.backing(t.ar)
    local onScreen = t.onScreen or r.onScreen
    if not r.ovl or not onScreen then return end
    local m = r.transform
    if t.transform ~= nil then m = getmetatable(r.krolParent) == Matrix and t.transform * r.krolParent or t.transform end
    drawPicture(r.ovl, t.source or r.source or emptyRect, onScreen, m, t.modColor or r.modColor)
end
if not krol.feature.drawOverlayCall then Draw.OVL = nil end
function Draw:Rect(rect, color)
    if rect == nil or color == nil then return end
    krol.fill(rect.left, rect.top, rect.right, rect.bottom, color.r or 0, color.g or 0, color.b or 0, color.a or 255)
end
-- A line one pixel wide from point to point, and a filled triangle, in a color (the later games' puzzles draw their
-- links and tiles so). Drawn as runs of the screen's fill, not smoothed: games 19 to 22 and the Dossier games draw them
-- as plain Direct3D primitives with no smoothing.
function Draw:Line(a, b, color)
    if a == nil or b == nil or color == nil then return end
    local x0, y0, x1, y1 = math.floor(a.x + 0.5), math.floor(a.y + 0.5), math.floor(b.x + 0.5), math.floor(b.y + 0.5)
    local cr, cg, cb, ca = color.r or 0, color.g or 0, color.b or 0, color.a or 255
    local dx, dy = math.abs(x1 - x0), math.abs(y1 - y0)
    if dy == 0 then krol.fill(math.min(x0, x1), y0, math.max(x0, x1) + 1, y0 + 1, cr, cg, cb, ca) return end
    if dx == 0 then krol.fill(x0, math.min(y0, y1), x0 + 1, math.max(y0, y1) + 1, cr, cg, cb, ca) return end
    local steps = math.max(dx, dy)
    for i = 0, steps do
        local x = math.floor(x0 + (x1 - x0) * i / steps + 0.5)
        local y = math.floor(y0 + (y1 - y0) * i / steps + 0.5)
        krol.fill(x, y, x + 1, y + 1, cr, cg, cb, ca)
    end
end
-- (Games 20, 21, 22 to 25, 01R and D02: a circle, given as a table with `center` and `radius`, is drawn as a strip of
-- 19 lines through 20 points, the k-th at k/19 of a turn from the center, across by the cosine and down by the sine, in
-- the color given. Game 20's driving puzzle draws its obstacles so in cheat mode. The error's words are the game's,
-- from the package; a package without them: this project's words.)
function Draw:Circle(circle, color)
    if type(circle) ~= "table" or not isValue(circle.center) or tonumber(circle.radius) == nil then
        local words = krol.program_text("draw-errors", "not_circle")
        error((words ~= nil and words ~= "") and words or "Draw:Circle needs a table with center and radius", 2)
    end
    if color == nil then return end
    local cx, cy, rad = circle.center.x or 0, circle.center.y or 0, tonumber(circle.radius)
    local px, py = cx + rad, cy
    for k = 1, 19 do
        local turn = k / 19 * 2 * math.pi
        local x, y = cx + math.cos(turn) * rad, cy + math.sin(turn) * rad
        Draw.Line(Draw, { x = px, y = py }, { x = x, y = y }, color)
        px, py = x, y
    end
end
if not krol.feature.drawCircle then Draw.Circle = nil end
-- (The first Dossier game and game 19: their Draw has a rectangle and a triangle only, no line.)
if not krol.feature.drawLine then Draw.Line = nil end
-- (Games 22 to 25 and 01R, as game 22 does: colors may be given for the second and third corners too, the third
-- being the first's when not given, and they are blended across the triangle; filled at pixel centers. Games 26 to 32's
-- override `DrawTri` the same, its corners' colors given so, as games 26 and 31 do.)
function Draw:Tri(a, b, c, color, color2, color3)
    if a == nil or b == nil or c == nil or color == nil then return end
    if (krol.feature.triangleCornerColors or KrolBoot.forFramework ~= nil) and (isValue(color2) or isValue(color3)) then
        local c1 = color
        local c2 = isValue(color2) and color2 or color
        local c3 = isValue(color3) and color3 or color
        local det = (b.y - c.y) * (a.x - c.x) + (c.x - b.x) * (a.y - c.y)
        if det == 0 then return end
        local top, bottom = math.floor(math.min(a.y, b.y, c.y)), math.ceil(math.max(a.y, b.y, c.y))
        local left, right = math.floor(math.min(a.x, b.x, c.x)), math.ceil(math.max(a.x, b.x, c.x))
        for y = top, bottom - 1 do
            local yc = y + 0.5
            for x = left, right - 1 do
                local xc = x + 0.5
                local l1 = ((b.y - c.y) * (xc - c.x) + (c.x - b.x) * (yc - c.y)) / det
                local l2 = ((c.y - a.y) * (xc - c.x) + (a.x - c.x) * (yc - c.y)) / det
                local l3 = 1 - l1 - l2
                if l1 >= 0 and l2 >= 0 and l3 >= 0 then
                    local function part(k, d) return (c1[k] or d) * l1 + (c2[k] or d) * l2 + (c3[k] or d) * l3 end
                    krol.fill(x, y, x + 1, y + 1, part("r", 0), part("g", 0), part("b", 0), part("a", 255))
                end
            end
        end
        return
    end
    local pts = { { a.x, a.y }, { b.x, b.y }, { c.x, c.y } }
    local top = math.floor(math.min(a.y, b.y, c.y))
    local bottom = math.ceil(math.max(a.y, b.y, c.y))
    for y = top, bottom - 1 do
        local yc = y + 0.5
        local lo, hi = nil, nil
        for i = 1, 3 do
            local p, q = pts[i], pts[i % 3 + 1]
            if (p[2] <= yc and q[2] > yc) or (q[2] <= yc and p[2] > yc) then
                local x = p[1] + (yc - p[2]) * (q[1] - p[1]) / (q[2] - p[2])
                lo = lo and math.min(lo, x) or x
                hi = hi and math.max(hi, x) or x
            end
        end
        if lo then krol.fill(math.floor(lo + 0.5), y, math.floor(hi + 0.5), y + 1, color.r or 0, color.g or 0, color.b or 0, color.a or 255) end
    end
end
function draw.Override(r, u)
    if r.Render then r.Render(u) end
end
-- (Game 19: every record's `Render` draws it at once, as the frame would, when it is active and not done: an Override
-- by its script's Render, any other kind by its own drawing. The puzzles draw the piece in hand so from
-- `Scene.RenderAttachment`.)
if krol.feature.renderMethodDraws then
    function Methods:Render()
        local r = krol.backing(self)
        -- (A plain yes or no given as `active` is its answer at once, as there; a test, its last answer; none, active.)
        local on = r.test
        if on == nil then on = true elseif type(on) ~= "boolean" then on = r.krolActive end
        if on and not r.done and draw[r.kind] then draw[r.kind](r, self) end
    end
end

