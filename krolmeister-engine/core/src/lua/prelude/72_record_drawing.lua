-- Part of the Krolmeister Project (2019-2026).
-- ── drawing the records ───────────────────────────────────────────────────
local draw = {}

function draw.Particle(r)
    if not r.ovl then return end
    -- (A speck's color held to 0..255 just as math.max(0, math.min(255, v)) holds it: 255 and above, and NaN, give 255;
    -- a value of another type is left to those two.)
    local clamp = function(v)
        if type(v) ~= "number" then return math.max(0, math.min(255, v)) end
        if v < 255 then
            if v > 0 then return v end
            return 0
        end
        return 255
    end
    -- (Specks are in the room's own measure where the record scrolls with the room.)
    local m = r.transform
    local dx, dy = 0, 0
    if getmetatable(m) == Matrix then dx, dy = m.tx, m.ty end
    local ovl, drawMoved, cos, sin = r.ovl, krol.image_draw_moved, math.cos, math.sin
    -- (A source's edges, read once for every speck that shows it: the specks of a record share a few.)
    local edges = {}
    local list = r.particles
    for i = 1, #list do
        local p = list[i]
        local s = p.source
        if type(s) == "userdata" then
            local e = edges[s]
            if not e then
                e = { s.left, s.top, s.right, s.bottom }
                edges[s] = e
            end
            local left, top, right, bottom = e[1], e[2], e[3], e[4]
            -- (Games 22 to 25 and 01R's specks say where they are seen: see the specks' stages.)
            local x, y, size = p.drawX or p.x, p.drawY or p.y, p.drawSize or p.size
            local sizeX = p.drawSizeX or size
            local sw, sh = right - left, bottom - top
            local w, h = sw * sizeX / 2, sh * size / 2
            local turn = p.drawAngle or 0
            if w >= 0.5 and h >= 0.5 and turn ~= 0 then
                -- (The frame's points, from its top left, turned by the angle with y upward and then drawn at the
                -- speck's sizes across and down, centered on it.)
                local cs, sn = cos(turn), sin(turn)
                drawMoved(ovl, left, top, right, bottom, 0, 0, sw, sh, sizeX * cs, -size * sn, sizeX * sn, size * cs,
                          x + dx - sizeX * (sw / 2 * cs + sh / 2 * sn), y + dy + size * (sw / 2 * sn - sh / 2 * cs),
                          clamp(p.a), clamp(p.r), clamp(p.g), clamp(p.b))
            elseif w >= 0.5 and h >= 0.5 then
                drawMoved(ovl, left, top, right, bottom, x - w + dx, y - h + dy, x + w + dx, y + h + dy, 1, 0, 0, 1, 0, 0,
                          clamp(p.a), clamp(p.r), clamp(p.g), clamp(p.b))
            end
        end
    end
end

local function onlyMoved(m) return m.a == 1 and m.b == 0 and m.c == 0 and m.d == 1 end

function draw.Movie(r)
    -- (Games 26 to 32, as games 30 and 31 do it (the film's rectangles are set as it is made): an onScreen not given or
    -- empty is the film's own size at the screen's top left, and so is an empty source; the record's own fields stay as
    -- given. Games 26 and 29 the same. Game 32 has the same setting with an emptiness test of its own: empty only when
    -- both its width and its height are 0.)
    local givenRect = r.onScreen
    local filmSized = r.movieId and r.krolFilmWidth and (not isValue(givenRect) or (krol.feature.filmEmptyBothZero and givenRect.right == givenRect.left and givenRect.bottom == givenRect.top)
        or (not krol.feature.filmEmptyBothZero and (givenRect.right <= givenRect.left or givenRect.bottom <= givenRect.top)))
    if filmSized then
        -- (Games 30 to 32: a Bink 2 film's own place, kept at the end of its file, in place of the screen's top left; its
        -- source is that place's size from the frame's top left.)
        local p = r.krolFilmPlace
        if p then
            return draw.Movie(setmetatable({ onScreen = Rect:New(p[1], p[2], p[3], p[4]), source = Rect:New(0, 0, p[3] - p[1], p[4] - p[2]),
                                             krolSourcePart = true },
                                           { __index = r }))
        end
        return draw.Movie(setmetatable({ onScreen = Rect:New(0, 0, r.krolFilmWidth, r.krolFilmHeight), source = Rect:New(0, 0, r.krolFilmWidth, r.krolFilmHeight) }, { __index = r }))
    end
    if not (r.movieId and r.frame and r.onScreen) then return end
    -- (A film's `volume` set while it plays reaches its sound track, as the original sets it at each setting: games
    -- 26 to 32 at once (framework/16_record_field_access.lua's writer), the second Dossier game here at the film's next
    -- drawing.)
    if r.filmVolume then
        local v = KrolBoot.filmVolume(r)
        if v ~= r.filmVolume then
            r.filmVolume = v
            krol.movie_volume(r.movieId, v)
        end
    end
    local o = r.onScreen
    local m = r.transform
    if getmetatable(m) ~= Matrix then m = Matrix.identity end
    local c = r.modColor
    if not isValue(c) then c = nil end
    -- (Games 22 to 25 and 01R, and games 30 to 32's film at its own place: only the movie's `source` part is drawn, into
    -- `onScreen`. Game 23 keeps four small views
    -- of Miwako at the desk in one movie and shows, at each turn of the lobby, the one that fits it, which drawing the
    -- whole movie would not.)
    local s = r.source
    if (krol.feature.movieSourcePart or r.krolSourcePart) and isValue(s) and s.right > s.left and s.bottom > s.top then
        krol.movie_draw_part(r.movieId, r.frame, s.left, s.top, s.right, s.bottom, o.left, o.top, o.right, o.bottom, m.a, m.b, m.c, m.d, m.tx, m.ty,
                             c and c.a or 255, c and c.r or 255, c and c.g or 255, c and c.b or 255)
        return
    end
    if c == nil and onlyMoved(m) then
        krol.movie_draw(r.movieId, r.frame, o.left + m.tx, o.top + m.ty, o.right + m.tx, o.bottom + m.ty)
    else
        krol.movie_draw(r.movieId, r.frame, o.left, o.top, o.right, o.bottom, m.a, m.b, m.c, m.d, m.tx, m.ty,
                        c and c.a or 255, c and c.r or 255, c and c.g or 255, c and c.b or 255)
    end
end

-- A column of -1 in a conversation's sheet (games 19 to 21 and the second Dossier game): in game 19 the film plays by
-- itself, from its first frame once the line's sound has begun (`r.freeMs`, the time since then), held at its last;
-- in games 20, 21 and the second Dossier game the film shows the sheet's own frame number, held at its last.
function KrolBoot.sheetColumn(r, i, value, sheetFrame)
    if value ~= -1 or not r.convoBegun then return value end
    if krol.feature.sheetFilmRunsFree then
        local ms = r.sheetFrameMs and r.sheetFrameMs[i]
        if not (r.freeMs and ms and ms > 0) then return 0 end
        return math.floor(r.freeMs / ms)
    end
    if krol.feature.sheetFilmShowsFrame then return sheetFrame end
    return value
end

function draw.Xsheet(r)
    local sheet = r.sheet
    if not (sheet and r.sheetIds) then return end
    local sheetFrame = math.min(tonumber(r.frame) or 0, r.lastFrame or 0)
    local row = sheet.rows[sheetFrame]
    if not row then return end
    for i = 1, 4 do
        local id = r.sheetIds[i]
        local column = row[i] and KrolBoot.sheetColumn(r, i, row[i], sheetFrame)
        if id and column and column >= 0 then
            local o = sheet.videos[i].at
            -- (Games 26 to 32, as game 31 does it (the sheet's load and render): each video is made with the
            -- sheet's rectangle as its place and the part of the film of that rectangle's size from its top left as its
            -- source, and drawn through the record's world transform with its alpha.)
            if KrolBoot.forFramework ~= nil then
                local m, c = r.transform, r.modColor
                if getmetatable(m) ~= Matrix then m = Matrix.identity end
                if not isValue(c) then c = nil end
                krol.movie_draw_part(id, column, 0, 0, o.right - o.left, o.bottom - o.top, o.left, o.top, o.right, o.bottom,
                                     m.a, m.b, m.c, m.d, m.tx, m.ty, c and c.a or 255, c and c.r or 255, c and c.g or 255, c and c.b or 255)
            else
                -- (Games 22 to 25 and 01R, as game 22 does: each video in index order through the record's transform
                -- and color, as a movie is drawn.)
                local m, c = r.transform, r.modColor
                if krol.feature.sheetThroughTransform and ((getmetatable(m) == Matrix and not (onlyMoved(m) and m.tx == 0 and m.ty == 0)) or isValue(c)) then
                    if getmetatable(m) ~= Matrix then m = Matrix.identity end
                    if not isValue(c) then c = nil end
                    krol.movie_draw(id, column, o.left, o.top, o.right, o.bottom, m.a, m.b, m.c, m.d, m.tx, m.ty,
                                    c and c.a or 255, c and c.r or 255, c and c.g or 255, c and c.b or 255)
                else
                    krol.movie_draw(id, column, o.left, o.top, o.right, o.bottom)
                end
            end
        end
    end
end

