-- Part of the Krolmeister Project (2019-2026).
-- ── where the scene and the interface lie on the screen ──────────────────
-- What is drawn is drawn in the drawer's own figures, the scene's or the interface's, and put on the screen through a
-- view: a shift and a scale. In the Dossier game both are the screen's own. In games 22 to 25 and 01R the screen is 800
-- by 600 and the interface is drawn there at its own size; the scene, which the boot script describes as a viewport of
-- 640 by 385, 44 down in a window of 640 by 480, is enlarged by the screen's width over that window's (five fourths),
-- so that it fills the width between the interface's strips (55 to 536). The pointer goes the other way: into the
-- scene's figures for the scene, the interface's for it.
local plainView = { x = 0, y = 0, s = 1 }
local sceneView, uiView, view = plainView, plainView, plainView
local function useView(v) view = v end
local function inView(v, x, y) return (x - v.x) / v.s, (y - v.y) / v.s end
local function scenePointer()
    local x, y, a, b, c, d, clickEvent, rightEvent = krol.pointer()
    -- (Games 22 to 25 and 01R: the scene's records are told a click as the button's going down and up made it, however
    -- quick, and a press or a letting go by the button's state against the last frame's.)
    if krol.feature.sceneClickFromButtonEdges then a, d = clickEvent, rightEvent end
    x, y = inView(sceneView, x, y)
    -- (Games 22 to 25 and 01R: the scene's point is cut toward zero, x / 1.25 and y / 1.25 - 44.)
    if krol.feature.scenePointCutWhole and sceneView ~= plainView then x, y = krol.whole.toward(x), krol.whole.toward(y) end
    return x, y, a, b, c, d
end
-- (cursorMoveTo: the game moves the pointer to a point of the scene, as the system's pointer is moved: it is read
-- there, through the scene's view, until the hand moves it; see Cursor:MoveTo.)
if krol.feature.cursorMoveTo then
    local rawPointer, moved = krol.pointer, nil
    function KrolBoot.pointerTo(x, y)
        local rx, ry = rawPointer()
        moved = { math.floor(sceneView.x + x * sceneView.s + 0.5), math.floor(sceneView.y + y * sceneView.s + 0.5), rx, ry }
    end
    krol.pointer = function()
        local x, y, a, b, c, d, e, f, g = rawPointer()
        if moved then
            if x == moved[3] and y == moved[4] then x, y = moved[1], moved[2] else moved = nil end
        end
        return x, y, a, b, c, d, e, f, g
    end
end
do
    local raw = {}
    for _, name in ipairs({ "image_draw", "image_draw_moved", "movie_draw", "text_draw", "fill", "clip", "hole", "hole_placed" }) do raw[name] = krol[name] end
    local function rect(l, t, r, b)
        local k = view.s
        return view.x + l * k, view.y + t * k, view.x + r * k, view.y + b * k
    end
    local function moved(a, b, c, d, tx, ty)
        local k = view.s
        return a * k, b * k, c * k, d * k, tx * k + view.x, ty * k + view.y
    end
    -- (Each call is given on untouched while the view is the screen's own: the engine counts what it is given.)
    local mapped = {}
    function mapped.image_draw(name, sl, st, sr, sb, x, y)
        if view.s == 1 then return raw.image_draw(name, sl, st, sr, sb, x + view.x, y + view.y) end
        local w, h = (sr or 0) - (sl or 0), (sb or 0) - (st or 0)
        if w <= 0 or h <= 0 then w, h = krol.image_size(name) end
        if not w then return end
        raw.image_draw_moved(name, sl, st, sr, sb, x, y, x + w, y + h, moved(1, 0, 0, 1, 0, 0))
    end
    function mapped.image_draw_moved(name, sl, st, sr, sb, l, t, r, b, ma, mb, mc, md, mx, my, ...)
        local a, b2, c, d, tx, ty = moved(ma or 1, mb or 0, mc or 0, md or 1, mx or 0, my or 0)
        raw.image_draw_moved(name, sl, st, sr, sb, l, t, r, b, a, b2, c, d, tx, ty, ...)
    end
    function mapped.movie_draw(id, frame, l, t, r, b, ma, mb, mc, md, mx, my, ...)
        if ma == nil then
            if view.s == 1 then return raw.movie_draw(id, frame, l + view.x, t + view.y, r + view.x, b + view.y) end
            local a, b2, c, d, tx, ty = moved(1, 0, 0, 1, 0, 0)
            return raw.movie_draw(id, frame, l, t, r, b, a, b2, c, d, tx, ty, 255, 255, 255, 255)
        end
        local a, b2, c, d, tx, ty = moved(ma, mb, mc, md, mx, my)
        raw.movie_draw(id, frame, l, t, r, b, a, b2, c, d, tx, ty, ...)
    end
    function mapped.text_draw(text, kind, size, l, t, r, b, ...)
        local l2, t2, r2, b2 = rect(l, t, r, b)
        raw.text_draw(text, kind, size * view.s, l2, t2, r2, b2, ...)
    end
    function mapped.fill(l, t, r, b, ...)
        local l2, t2, r2, b2 = rect(l, t, r, b)
        raw.fill(l2, t2, r2, b2, ...)
    end
    function mapped.clip(l, t, r, b)
        if l == nil then return raw.clip() end
        raw.clip(rect(l, t, r, b))
    end
    function mapped.hole_placed(name, sl, st, sr, sb, l, t, r, b, ma, mb, mc, md, mx, my)
        local a, b2, c, d, tx, ty = moved(ma or 1, mb or 0, mc or 0, md or 1, mx or 0, my or 0)
        raw.hole_placed(name, sl, st, sr, sb, l, t, r, b, a, b2, c, d, tx, ty)
    end
    function mapped.hole(x, y, what, ...)
        if x == nil then return raw.hole() end
        if type(what) == "number" then what = what * view.s end
        raw.hole(view.x + x * view.s, view.y + y * view.s, what, ...)
    end
    for name, f in pairs(mapped) do
        local plain = raw[name]
        krol[name] = function(...)
            if view == plainView then return plain(...) end
            return f(...)
        end
    end
end

Viewport = { size = Rect:New(0, 0, krol.screen_width or 800, krol.screen_height or 600) }
ViewportInit = {}
function ViewportInit:Create(config)
    -- (The node's turning margins and turn-about strip are given here, with the viewport, in each of games 22 to 25 and 01R's
    -- boot script; see the node in `krol_tick`.)
    KrolBoot.viewportConfig = type(config) == "table" and config or nil
    -- (The scene's part of the screen: the whole, less the strip the interface is given along the bottom.)
    if type(config) == "table" and isValue(config.location) then
        local l = config.location
        Viewport.size = Rect:New(l.left, l.top, l.right, l.bottom - (tonumber(config.uiHeight) or 0))
        -- (In games 20 to 25, 01R and the second Dossier game the scene is drawn there, its own top left corner at the viewport's, the whole
        -- window the boot script names enlarged to the 800 by 600 screen. Game 19 the same: its viewport and its
        -- screen's set-up (the forced width and height, 800 by 600 when not set) are game 22's, its boot describes the
        -- same window, and its interface's scripts place their panels on the 800 by 600 screen.)
        if krol.feature.sceneViewScaledToScreen then
            local w = isValue(config.windowRes) and (config.windowRes.right - config.windowRes.left) or 640
            local s = 800 / (w > 0 and w or 640)
            sceneView = { x = l.left * s, y = l.top * s, s = s }
            -- (Game 19: the viewport also answers `transform`, the scaling from the window the boot names to the screen
            -- across and down (800 and 600 over the window's width and height), and `location`, the boot's location so
            -- scaled, cut to whole numbers; its puzzles place the piece in hand by them.)
            if krol.feature.viewportTransformLocation then
                local h = isValue(config.windowRes) and (config.windowRes.bottom - config.windowRes.top) or 480
                local sx, sy = s, 600 / (h > 0 and h or 480)
                Viewport.transform = Matrix:Scale(sx, sy)
                Viewport.location = Rect:New(krol.whole.toward(l.left * sx), krol.whole.toward(l.top * sy),
                                             krol.whole.toward(l.right * sx), krol.whole.toward(l.bottom * sy))
            end
            -- (The scripts read the viewport as the scene's own rectangle, from zero: a scene's background is one
            -- overlay whose picture, 640 by 385, is drawn from `Viewport.size` to `Viewport.size`; the boot's turning
            -- places start at zero; the camera turns about `Viewport.size.centerV`. With the window's place kept here,
            -- the calligraphy's paper would be stretched over the rows its picture lacks and drawn 17 rows low, and its
            -- strokes would never pass.)
            Viewport.size = Rect:New(0, 0, Viewport.size.right - Viewport.size.left, Viewport.size.bottom - Viewport.size.top)
        end
    end
end

-- A transform of the flat screen: a point x, y goes to x*a + y*c + tx, x*b + y*d + ty. Multiplying two gives the one
-- that does the first and then the second. (The scripts give a third, depth, number that is not used.) (The scripts
-- also read one by its rows, each four numbers: the action panel takes a picture's scaling from the first row's x and
-- the second row's y. The rows are laid out as the transform above reads, the original drawing layout: games 22 to 25
-- and 01R, the two Dossier games, games 19, 20 and 21 and games 26 to 31, each answering row i of its four by four
-- matrix as a vector of four.) (A perspective's whole matrix, where it has one, gives its own rows: see
-- `Matrix:Perspective`.)
function KrolBoot.row4(m, i)
    local q = krol.backing(m).m4
    if q then return Vector:New(q[i * 4 - 3], q[i * 4 - 2], q[i * 4 - 1], q[i * 4]) end
    return nil
end
Matrix = valueType({
    [1] = function(m) return KrolBoot.row4(m, 1) or Vector:New(m.a, m.b, 0, 0) end,
    [2] = function(m) return KrolBoot.row4(m, 2) or Vector:New(m.c, m.d, 0, 0) end,
    [3] = function(m) return KrolBoot.row4(m, 3) or Vector:New(0, 0, 1, 0) end,
    [4] = function(m) return KrolBoot.row4(m, 4) or Vector:New(m.tx, m.ty, 0, 1) end,
})
local function matrix(a, b, c, d, tx, ty) return krol.object({ a = a, b = b, c = c, d = d, tx = tx, ty = ty }, Matrix) end
Matrix.__mul = function(m, n)
    if getmetatable(m) ~= Matrix then return n end
    if getmetatable(n) ~= Matrix then return m end
    return matrix(m.a * n.a + m.b * n.c, m.a * n.b + m.b * n.d, m.c * n.a + m.d * n.c, m.c * n.b + m.d * n.d,
                  m.tx * n.a + m.ty * n.c + n.tx, m.tx * n.b + m.ty * n.d + n.ty)
end
Matrix.identity = matrix(1, 0, 0, 1, 0, 0)
-- (Made from one matrix: a copy of it, its whole too where it keeps one, as in games 20 to 25, 01R and the second
-- Dossier game, whose transform states hand out copies of their transform so.)
function Matrix:New(...)
    local v = { ... }
    if #v >= 16 then return matrix(v[1], v[2], v[5], v[6], v[13], v[14]) end
    if select("#", ...) == 1 and getmetatable(v[1]) == Matrix then
        local m, q = v[1], krol.backing(v[1]).m4
        local copy = matrix(m.a, m.b, m.c, m.d, m.tx, m.ty)
        if q then krol.backing(copy).m4 = { unpack(q, 1, 16) } end
        return copy
    end
    return matrix(1, 0, 0, 1, 0, 0)
end
-- (A perspective, for games 22 to 25 and 01R's snow: kept as its four numbers, which the specks are seen through; as a
-- flat transform it leaves things where they are. As the scripts use it: field of view upward in radians, the width to
-- height, the near and far planes.)
function Matrix:Perspective(fovy, aspect, zN, zF)
    local m = matrix(1, 0, 0, 1, 0, 0)
    local b = krol.backing(m)
    b.fovy, b.aspect, b.zN, b.zF = tonumber(fovy), tonumber(aspect), tonumber(zN), tonumber(zF)
    -- (Games 22 to 25 and 01R: the left-handed perspective of the original's drawing, a whole four by four matrix, kept
    -- beside the flat one (left as it was) and read by its rows: h = cot(fovy / 2), w = h / aspect, rows [w 0 0 0], [0
    -- h 0 0], [0 0 zF/(zF-zN) 1], [0 0 -zN zF/(zF-zN) 0].)
    if krol.feature.perspectiveWholeMatrix and b.fovy and b.aspect and b.zN and b.zF and b.zF ~= b.zN then
        local h = 1 / math.tan(b.fovy / 2)
        local w = h / b.aspect
        local q = b.zF / (b.zF - b.zN)
        b.m4 = { w, 0, 0, 0, 0, h, 0, 0, 0, 0, q, 1, 0, 0, -b.zN * q, 0 }
    end
    return m
end
function Matrix:Translation(x, y) return matrix(1, 0, 0, 1, tonumber(x) or 0, tonumber(y) or 0) end
Matrix.Translate = Matrix.Translation
function Matrix:Scale(x, y) return matrix(tonumber(x) or 1, 0, 0, tonumber(y) or tonumber(x) or 1, 0, 0) end
-- (About the axis out of the screen, which is taken on trust; the angle is in radians, as the map's script works it
-- out.)
function Matrix:RotateAngle(axis, angle)
    local t = tonumber(angle) or 0
    -- (The first Dossier game: the axis is named, "x", "y" or "z", and any other is an error.
    -- A turn about the axis across or down the screen leaves the flat picture squeezed down or across.)
    if krol.feature.rotateNamedAxis then
        if axis == "x" then return matrix(1, 0, 0, math.cos(t), 0, 0) end
        if axis == "y" then return matrix(math.cos(t), 0, 0, 1, 0, 0) end
        if axis ~= "z" then error("a turn's axis must be x, y or z", 2) end
    end
    return matrix(math.cos(t), math.sin(t), -math.sin(t), math.cos(t), 0, 0)
end
-- (The same under a second name, as the original binds both to one function: game 22's car uses it.)
Matrix.RotationAngle = Matrix.RotateAngle
-- (Games 19 to 25, 01R and the Dossier games: a turn by an angle in radians about an axis given as a vector of three
-- parts (another is the game's argument error), the axis made of length one first, as a whole four by four matrix
-- (row vectors): rows [c + x x (1 - c), x y (1 - c) + z s, x z (1 - c) - y s, 0], [x y (1 - c) - z s, c + y y (1 - c),
-- y z (1 - c) + x s, 0], [x z (1 - c) + y s, y z (1 - c) - x s, c + z z (1 - c), 0], [0 0 0 1], c and s the angle's
-- cosine and sine, made as Matrix:New makes one of sixteen numbers. About z it is RotateAngle's turn; game 20's
-- alleyway arrow turns so. Both names are the one function.)
if not krol.feature.managerFramework and not krol.feature.matrixScaleTurnMove then
    function Matrix:RotateAxis(v, angle)
        if getmetatable(v) ~= Vector or rawget(v, "krolParts") ~= 3 then
            local w = krol.program_text("quaternion-errors", "axis_3d")
            error(string.format("bad argument #1 to 'RotateAxis' (%s)", (w ~= nil and w ~= "") and w or "the axis must be a vector of three parts"), 2)
        end
        local t = tonumber(angle)
        if t == nil then error(string.format("bad argument #2 to 'RotateAxis' (number expected, got %s)", angle == nil and "no value" or type(angle)), 2) end
        local x, y, z = v.x, v.y, v.z
        local n = math.sqrt(x * x + y * y + z * z)
        if n > 0 then x, y, z = x / n, y / n, z / n end
        local c, s = math.cos(t), math.sin(t)
        local k = 1 - c
        return Matrix:New(c + x * x * k, x * y * k + z * s, x * z * k - y * s, 0,
                          x * y * k - z * s, c + y * y * k, y * z * k + x * s, 0,
                          x * z * k + y * s, y * z * k - x * s, c + z * z * k, 0,
                          0, 0, 0, 1)
    end
    Matrix.RotationAxis = Matrix.RotateAxis
end

-- A point ("coord") is turned and moved; anything else (a direction) is only turned.
function Matrix:Transform(what, v)
    local x, y = v.x * self.a + v.y * self.c, v.x * self.b + v.y * self.d
    if what == "coord" then x, y = x + self.tx, y + self.ty end
    return Vector:New(x, y)
end
function Matrix:Inverse()
    local det = self.a * self.d - self.b * self.c
    if det == 0 then return Matrix.identity end
    local a, b, c, d = self.d / det, -self.b / det, -self.c / det, self.a / det
    return matrix(a, b, c, d, -(self.tx * a + self.ty * c), -(self.tx * b + self.ty * d))
end
-- (Game 19: a matrix's row is written as it is read, row 1 to 4 given a vector of four, into the drawing layout above
-- (rows 1 and 2 the turn and scaling, row 4 the move; the flat transform keeps no third row). Its puzzles move the
-- piece in hand so. Also: the key is taken by the Lua library's integer check (a key that is no number its "number
-- expected" argument error), the value by the game's vector reader (a value without the vector's metatable its error,
-- as a vector's + takes one), then a row other than 1 to 4 and a vector not of four parts are each the game's
-- argument error with its words from the package (packager rule "matrix-errors"), all raised at the script's write.)
-- (Games 26 to 31 the same, but the value is taken by Lua's own type check for the game's vector, every vector is of
-- four parts, and the row is written into the matrix's whole four by four, kept from then on: see below.)
KrolBoot.matrixWhole = krol.feature.managerFramework and not krol.feature.matrixScaleTurnMove
if krol.feature.matrixRowWritable or KrolBoot.matrixWhole then
    local plainWrite = Matrix.__newindex
    local function argError(n, why) error(string.format("bad argument #%d to '?' (%s)", n, why), 3) end
    local function words(name, fallback, n)
        local w = krol.program_text("matrix-errors", name)
        if w == nil or w == "" then w = fallback end
        return string.format((string.gsub(w, "%%i", "%%d")), n)
    end
    Matrix.__newindex = function(m, k, v)
        local row = tonumber(k)
        if row == nil then argError(2, "number expected, got " .. type(k)) end
        row = krol.whole.nearest(row)
        if KrolBoot.matrixWhole and getmetatable(v) ~= Vector then
            KrolBoot.typeError(2, 3, "?", KrolBoot.typeName("vector", "Vector"), v, true)
        end
        if getmetatable(v) ~= Vector then
            local w, name = krol.program_text("vector-errors", "no_metatable"), krol.program_text("vector-errors", "vector_type")
            if name == nil or name == "" then name = krol.program_text("types", "vector") end
            if w ~= nil and w ~= "" and name ~= nil and name ~= "" then
                error(string.format((string.gsub(w, "%%i", "%%d")), 3, name), 2)
            end
            error("a matrix's row is a vector", 2)
        end
        if row < 1 or row > 4 then argError(2, words("no_field", "a matrix has no row %i", row)) end
        local parts = rawget(v, "krolParts") or 4
        if parts ~= 4 then argError(3, words("row_size", "a matrix's row is a vector of four parts, not %i", parts)) end
        local x, y = tonumber(v.x) or 0, tonumber(v.y) or 0
        if row == 1 then plainWrite(m, "a", x) plainWrite(m, "b", y)
        elseif row == 2 then plainWrite(m, "c", x) plainWrite(m, "d", y)
        elseif row == 4 then plainWrite(m, "tx", x) plainWrite(m, "ty", y) end
        local q = krol.backing(m).m4
        if q == nil and KrolBoot.matrixWhole then
            q = KrolBoot.matrixNumbers(m)
            krol.backing(m).m4 = q
        end
        if q then q[row * 4 - 3], q[row * 4 - 2], q[row * 4 - 1], q[row * 4] = x, y, tonumber(v.z) or 0, tonumber(v.w) or 0 end
    end
end
-- (Games 26 to 31: a matrix is a whole four by four of singles, laid out as the drawing layout above reads it (row 4
-- the move), its flat parts row 1's and row 2's first two numbers and row 4's. `Matrix:New` takes 16 numbers (row by
-- row), 4 vectors (the rows, each its x, y, z and w) or 1 matrix (a copy), each by Lua's own argument checks; any other
-- count is the game's error, its words from the package (packager rule "matrix-errors"). A matrix so made keeps its
-- whole beside its flat parts, and its rows are read from the whole. A product of two matrices, either of them whole,
-- is the whole product, each number row by column; the inverse of a whole one is the whole inverse. A matrix made flat
-- (the makers, the identity, the records' transforms) keeps the flat product and inverse, which give the same numbers.)
-- `KrolBoot.matrixNumbers(m)`: a matrix's sixteen numbers, a fresh table.
function KrolBoot.matrixNumbers(m)
    local q = krol.backing(m).m4
    if q then return { unpack(q, 1, 16) } end
    return { m.a, m.b, 0, 0, m.c, m.d, 0, 0, 0, 0, 1, 0, m.tx, m.ty, 0, 1 }
end
if KrolBoot.matrixWhole then
    local f = krol.single
    local function wholeMatrix(q)
        for i = 1, 16 do q[i] = f(q[i]) end
        local m = matrix(q[1], q[2], q[5], q[6], q[13], q[14])
        krol.backing(m).m4 = q
        return m
    end
    local function methodPlace(i)
        return (debug.getinfo(2, "n") or {}).namewhat == "method" and i or i + 1
    end
    function Matrix:New(...)
        local n = select("#", ...)
        local v = { ... }
        local q = {}
        if n == 16 then
            for i = 1, 16 do
                q[i] = tonumber(v[i])
                if type(v[i]) ~= "number" and not (type(v[i]) == "string" and q[i] ~= nil) then
                    KrolBoot.typeError(2, methodPlace(i), "New", "number", v[i], true)
                end
            end
            return wholeMatrix(q)
        end
        if n == 4 then
            for i = 1, 4 do
                local r = v[i]
                if getmetatable(r) ~= Vector then
                    KrolBoot.typeError(2, methodPlace(i), "New", KrolBoot.typeName("vector", "Vector"), r, true)
                end
                q[i * 4 - 3], q[i * 4 - 2], q[i * 4 - 1], q[i * 4] = r.x, r.y, r.z, r.w
            end
            return wholeMatrix(q)
        end
        if n == 1 then
            if getmetatable(v[1]) ~= Matrix then
                KrolBoot.typeError(2, methodPlace(1), "New", KrolBoot.typeName("matrix", "Matrix"), v[1], true)
            end
            return wholeMatrix(KrolBoot.matrixNumbers(v[1]))
        end
        local w = krol.program_text("matrix-errors", "make_count")
        if w == nil or w == "" then w = "a matrix is made of 16 numbers, 4 vectors or 1 matrix, not %i" end
        error(string.format((string.gsub(w, "%%i", "%%d")), n), 2)
    end
    local flatProduct = Matrix.__mul
    Matrix.__mul = function(m, n)
        if getmetatable(m) ~= Matrix or getmetatable(n) ~= Matrix
           or (krol.backing(m).m4 == nil and krol.backing(n).m4 == nil) then
            return flatProduct(m, n)
        end
        local a, b, q = KrolBoot.matrixNumbers(m), KrolBoot.matrixNumbers(n), {}
        for i = 0, 3 do
            for j = 1, 4 do
                q[i * 4 + j] = a[i * 4 + 1] * b[j] + a[i * 4 + 2] * b[4 + j] + a[i * 4 + 3] * b[8 + j] + a[i * 4 + 4] * b[12 + j]
            end
        end
        return wholeMatrix(q)
    end
    -- (A whole matrix with no inverse gives the identity, as a flat one does.)
    local flatInverse = Matrix.Inverse
    function Matrix:Inverse()
        if krol.backing(self).m4 == nil then return flatInverse(self) end
        local a, q = KrolBoot.matrixNumbers(self), { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 }
        for c = 1, 4 do
            local p = c
            for r = c + 1, 4 do
                if math.abs(a[(r - 1) * 4 + c]) > math.abs(a[(p - 1) * 4 + c]) then p = r end
            end
            if a[(p - 1) * 4 + c] == 0 then return Matrix.identity end
            if p ~= c then
                for j = 1, 4 do
                    local x, y = (c - 1) * 4 + j, (p - 1) * 4 + j
                    a[x], a[y], q[x], q[y] = a[y], a[x], q[y], q[x]
                end
            end
            local d = a[(c - 1) * 4 + c]
            for j = 1, 4 do
                a[(c - 1) * 4 + j], q[(c - 1) * 4 + j] = a[(c - 1) * 4 + j] / d, q[(c - 1) * 4 + j] / d
            end
            for r = 1, 4 do
                local k = a[(r - 1) * 4 + c]
                if r ~= c and k ~= 0 then
                    for j = 1, 4 do
                        a[(r - 1) * 4 + j] = a[(r - 1) * 4 + j] - k * a[(c - 1) * 4 + j]
                        q[(r - 1) * 4 + j] = q[(r - 1) * 4 + j] - k * q[(c - 1) * 4 + j]
                    end
                end
            end
        end
        return wholeMatrix(q)
    end
end

