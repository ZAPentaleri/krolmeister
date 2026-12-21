-- Part of the Krolmeister Project (2019-2026).
-- ── the integer grid (games 30 and 31, whose originals have it) ──────────────────────────────────────────────
-- `AR:IntGrid{ ovl (a picture's name), sources = { { min, max, source (a rectangle of it) }, ... }, area (a rectangle),
-- tileSize (a point, made whole) }`, each an error of the original's when missing or of the wrong kind. Columns and
-- rows: the area's width and height over the tile's, cut; every cell 0; `dimensions` the two. Fill, Min and Max
-- ([rect,] v) set the cells under the rectangle (the cell holding its right and bottom edge included; the whole grid
-- with none) to v, the lesser, the greater; Sum([rect]) adds them. Each cell is drawn as the tile of the first source
-- whose min <= value < max, at its place in the area through the record's transform, in row order, white (the grid has
-- no modColor), opaque: the original leaves the record's alpha aside, only while it is visible; a value no source holds
-- keeps the cell's last tile, a cell never given one draws nothing.
if krol.feature.intGrid then
    function AR:IntGrid(t)
        if type(t) ~= "table" then programError("ar-fields", "table_expected", 3) end
        if type(t.ovl) ~= "string" then programError("intgrid", "need_ovl", 3) end
        if type(t.sources) ~= "table" then programError("intgrid", "need_sources", 3) end
        if type(t.area) ~= "userdata" then programError("intgrid", "need_area", 3) end
        if type(t.tileSize) ~= "userdata" then programError("intgrid", "need_tile_size", 3) end
        for _, s in ipairs(t.sources) do
            if type(s) ~= "table" or type(s.min) ~= "number" then programError("intgrid", "source_min", 3) end
            if type(s.max) ~= "number" then programError("intgrid", "source_max", 3) end
            if type(s.source) ~= "userdata" then programError("intgrid", "source_source", 3) end
        end
        local u = inner.make("IntGrid", t)
        local r = krol.backing(u)
        local whole = KrolBoot.roundHalfAway
        local tw, th = whole(t.tileSize.x), whole(t.tileSize.y)
        r.tileSize = Point:New(tw, th)
        local a = t.area
        local cols = tw ~= 0 and math.floor((a.right - a.left) / tw) or 0
        local rows = th ~= 0 and math.floor((a.bottom - a.top) / th) or 0
        r.dimensions = Point:New(cols, rows)
        r.krolCells, r.krolTiles = {}, {}
        for i = 1, cols * rows do r.krolCells[i] = 0 end
        return u
    end
    local function trunc(v) return v >= 0 and math.floor(v) or math.ceil(v) end
    local function cellsOf(r, rect)
        local d = r.dimensions
        if rect == nil then return 0, d.x, 0, d.y end
        local a, ts = r.area, r.tileSize
        local function clamp(v, n) return math.max(0, math.min(n, v)) end
        return clamp(trunc((rect.left - a.left) / ts.x), d.x), clamp(trunc((rect.right - a.left) / ts.x) + 1, d.x),
               clamp(trunc((rect.top - a.top) / ts.y), d.y), clamp(trunc((rect.bottom - a.top) / ts.y) + 1, d.y)
    end
    local function each(self, a, b, f)
        local r = krol.backing(self)
        local rect, v = a, b
        if b == nil then rect, v = nil, a end
        local c0, c1, r0, r1 = cellsOf(r, rect)
        for row = r0, r1 - 1 do
            for col = c0, c1 - 1 do
                local i = row * r.dimensions.x + col + 1
                r.krolCells[i] = f(r.krolCells[i], v)
            end
        end
    end
    function Methods:Fill(a, b) each(self, a, b, function(_, v) return v end) end
    function Methods:Min(a, b) each(self, a, b, function(c, v) return math.min(c, v) end) end
    function Methods:Max(a, b) each(self, a, b, function(c, v) return math.max(c, v) end) end
    function Methods:Sum(rect)
        local sum = 0
        each(self, rect, 0, function(c)
            sum = sum + c
            return c
        end)
        return sum
    end
    inner.draw.IntGrid = function(r)
        local d, a, ts = r.dimensions, r.area, r.tileSize
        if type(d) ~= "userdata" or type(r.ovl) ~= "string" or r.visible == false then return end
        local m = isMatrix(r.transform) and r.transform or Matrix.identity
        local a255 = 255
        for row = 0, d.y - 1 do
            for col = 0, d.x - 1 do
                local i = row * d.x + col + 1
                local v = r.krolCells[i]
                for _, s in ipairs(r.sources) do
                    if s.min <= v and v < s.max then
                        r.krolTiles[i] = s.source
                        break
                    end
                end
                local src = r.krolTiles[i]
                if src then
                    local l, t = a.left + col * ts.x, a.top + row * ts.y
                    krol.image_draw_moved(r.ovl, src.left, src.top, src.right, src.bottom, l, t, l + ts.x, t + ts.y,
                                          m.a, m.b, m.c, m.d, m.tx, m.ty, a255, 255, 255, 255)
                end
            end
        end
    end
end

