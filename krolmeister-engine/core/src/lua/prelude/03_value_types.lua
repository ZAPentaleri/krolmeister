-- Part of the Krolmeister Project (2019-2026).
-- ── value types ───────────────────────────────────────────────────────────
-- Each is an object of the engine's, as a record is (the scripts test for that), with its numbers in a table of its
-- own.
local function valueType(computed, wholeRect)
    local T = {}
    -- (Reading and writing a value's fields is done by the engine itself, for speed: the scripts do it thousands
    -- of times a frame. A field is one of the value's own numbers, or one worked out from them, or a method.)
    krol.value_meta(T, computed, wholeRect)
    return T
end
-- (Games 22 to 25 and 01R's rectangle holds whole numbers, as the original keeps one: a number given to make one is
-- rounded to the nearest, halves to the even one, as the Lua library's conversion does there; the corner moves cut
-- theirs toward zero.
-- Games 19, 20 and 21 and the Dossier games the same: their points and rectangles hold whole numbers by the same
-- conversion.)
krol.whole = { on = krol.feature.wholeNumberValues }
-- (Games 19 and D01: a point is made from two numbers only, no point or vector copied.)
krol.whole.twoOnly = krol.feature.pointFromNumbersOnly
function krol.whole.nearest(v)
    if type(v) ~= "number" then return v end
    local f = math.floor(v)
    local d = v - f
    if d > 0.5 or (d == 0.5 and f % 2 == 1) then return f + 1 end
    return f
end
function krol.whole.toward(v)
    if not krol.whole.on or type(v) ~= "number" then return v end
    return v >= 0 and math.floor(v) or math.ceil(v)
end
-- `KrolBoot.roundHalfAway(v, single)`: the originals' rounding, half away from zero (above 0 floor(v + 0.5), else
-- ceil(v - 0.5)); with `single` each step a single-precision number, as the hotspot's ref point is.
function KrolBoot.roundHalfAway(v, single)
    if single then
        v = krol.single(v)
        if v > 0 then return math.floor(krol.single(v + 0.5)) end
        return math.ceil(krol.single(v - 0.5))
    end
    return v >= 0 and math.floor(v + 0.5) or math.ceil(v - 0.5)
end
local function isValue(v) return type(v) == "userdata" end

-- (Games 30, 31 and 32: a point's `len`, read as a field after x and y, is its length, x x + y y kept single and its
-- square root single; its methods after that. Games 26 to 29's points answer x and y only; `lenSq` is no point's field
-- in any of them (in those games the name is a four-part vector's).)
Point = valueType(krol.feature.pointLenField
                  and { len = function(p) return krol.single(math.sqrt(krol.single(p.x * p.x + p.y * p.y))) end } or nil,
                  krol.whole.on and 2)
-- (Given a point or a vector in place of the numbers, it is copied: a later game's grid makes its corner so. In
-- games 22 to 25 and 01R a point holds whole numbers, as the original keeps one: numbers given are rounded to the
-- nearest, halves to the even one, and a point or vector copied is cut toward zero; games 20, 21 and D02 the same.
-- Games 19 and D01 take only numbers: anything else is the Lua library's "number expected" argument error, a number not
-- given too ("no value").
-- Games 20, 21, D02 and 22: made from one value or two only; any other count is the game's error naming the count
-- (packager rule "maker-errors"), raised at the script's call.)
krol.whole.counted = krol.feature.valueMakerCountError
function krol.whole.number(v, i, call, given)
    if type(v) == "number" then return v end
    if type(v) == "string" and tonumber(v) then return tonumber(v) end
    error(string.format("bad argument #%d to '%s' (number expected, got %s)", i, call,
                        given and (isValue(v) and "userdata" or type(v)) or "no value"), 3)
end
function krol.whole.countError(name, form, n)
    local w = krol.program_text("maker-errors", name)
    error(string.format((w ~= nil and w ~= "") and w or form, n), 3)
end
function Point:New(...)
    local x, y = ...
    local n = select("#", ...)
    if krol.whole.twoOnly then
        x, y = krol.whole.number(x, 1, "New", n >= 1), krol.whole.number(y, 2, "New", n >= 2)
    elseif krol.whole.counted and n ~= 1 and n ~= 2 then
        krol.whole.countError("point_count", "a point is made from two numbers or one point, not %i", n)
    end
    if type(x) == "table" or type(x) == "userdata" then
        x, y = krol.whole.toward(x.x), krol.whole.toward(x.y)
    elseif krol.whole.on then
        x, y = krol.whole.nearest(x), krol.whole.nearest(y)
    end
    if KrolBoot.single then x, y = KrolBoot.single(x), KrolBoot.single(y) end
    return krol.object({ x = x or 0, y = y or 0 }, Point)
end
-- (Games 26 to 32: a point's and a vector's parts are single-precision numbers, each part rounded so as a point or
-- vector is made, every answer of their arithmetic and transforms among them.)
if krol.feature.singlePrecisionParts then
    KrolBoot.single = function(v)
        if type(v) == "number" then return krol.single(v) end
        return v
    end
end
Point.__add = function(a, b) return Point:New(a.x + b.x, a.y + b.y) end
-- (The type's own constants are made anew each time they are read: the scripts change the fields of what they are
-- given, a layout setting its row's size to `Vector.origin` and adding to it. Kept as one shared value, the origin
-- itself would change, and the bento box's tray would lay its pieces in one row out of the tray, where the original
-- lays them in rows inside it.)
local function freshConstants(T, makers)
    setmetatable(T, { __index = function(_, k)
        local make = makers[k]
        if make then return make() end
    end })
end
freshConstants(Point, { origin = function() return Point:New(0, 0) end })
Point.__sub = function(a, b) return Point:New(a.x - b.x, a.y - b.y) end
-- (A point times a number, or times a point part by part: the mosaic's board is placed by `Point:New(3, 3) *
-- Point:New(30, 30)` tiles from its corner. Game 23 has it, game 22 not; in games 22 to 25 and 01R a number is cut
-- toward zero first, as game 23 does.)
Point.__mul = function(a, b)
    if type(a) == "number" then a, b = b, a end
    if type(b) == "number" then
        b = krol.whole.toward(b)
        return Point:New(a.x * b, a.y * b)
    end
    return Point:New(a.x * b.x, a.y * b.y)
end
Point.__unm = function(a) return Point:New(-a.x, -a.y) end
-- (Games 19, 20 and 21 and the Dossier games: a point has neither a product nor a negation, only its sum, difference
-- and equality.)
if krol.feature.pointNoProductNegation then Point.__mul, Point.__unm = nil, nil end
-- (Equal when their numbers are, x and y each: games 19 to 25, 01R and the Dossier games compare the two
-- whole numbers a point holds, games 26 to 32 the two single-precision numbers.)
Point.__eq = function(a, b) return a.x == b.x and a.y == b.y end
-- (Games 27 to 32 (each point's metatable has its own division): the left side must be the game's point, else Lua's own
-- argument error naming the point type, place 1; the right side a number (or a text Lua reads as one), taken as a
-- single-precision number, divides each part, else it must be a point too (the same error, place 2) and divides part
-- by part; each quotient single. A number divided by a point is so the place-1 error. Game 30's rails puzzle scales its
-- pieces by `size / size`. Game 26's point has no division: Lua's own arithmetic error.)
if krol.feature.pointDivision then
    Point.__div = function(a, b)
        local f = krol.single
        if getmetatable(a) ~= Point then KrolBoot.typeError(2, 1, "?", KrolBoot.typeName("point", "Point"), a, true) end
        local n = getmetatable(b) ~= Point and tonumber(b) or nil
        local bx, by
        if n ~= nil then
            bx = f(n)
            by = bx
        else
            if getmetatable(b) ~= Point then KrolBoot.typeError(2, 2, "?", KrolBoot.typeName("point", "Point"), b, true) end
            bx, by = b.x, b.y
        end
        return Point:New(f(a.x / bx), f(a.y / by))
    end
end

Rect = valueType({
    width = function(r) return r.right - r.left end,
    height = function(r) return r.bottom - r.top end,
    -- (Games 22 to 25 and 01R: the left and top sides and half the width and height in whole numbers, cut toward zero,
    -- as the original works the middle out.)
    center = function(r)
        if krol.whole.on then return Point:New(r.left + krol.whole.toward((r.right - r.left) / 2), r.top + krol.whole.toward((r.bottom - r.top) / 2)) end
        return Point:New((r.left + r.right) / 2, (r.top + r.bottom) / 2)
    end,
    -- (The later games' corners and middle as points, the middle also as a vector; games 26 to 31: its w 1.)
    centerV = function(r)
        local x, y = (r.left + r.right) / 2, (r.top + r.bottom) / 2
        if krol.feature.vectorMadeWOne then return Vector:New(x, y, 0, 1) end
        return Vector:New(x, y)
    end,
    leftTop = function(r) return Point:New(r.left, r.top) end,
    rightBottom = function(r) return Point:New(r.right, r.bottom) end,
    rightTop = function(r) return Point:New(r.right, r.top) end,
    leftBottom = function(r) return Point:New(r.left, r.bottom) end,
    -- (Games 26 to 32: the width and height as a point; game 31's puzzle framework sizes its pieces by it.)
    size = function(r)
        if not krol.feature.rectSizeField then return nil end
        return Point:New(r.right - r.left, r.bottom - r.top)
    end,
}, krol.whole.on and 1)
-- (Games 19 and D01: New is LTRB, four numbers each read by the Lua library's number check. Games 20, 21, D02 and 22:
-- one rectangle or four numbers; any other count the game's error naming it.)
function Rect:New(...)
    local l, t, r, b = ...
    local n = select("#", ...)
    if krol.whole.twoOnly then
        l, t = krol.whole.number(l, 1, "New", n >= 1), krol.whole.number(t, 2, "New", n >= 2)
        r, b = krol.whole.number(r, 3, "New", n >= 3), krol.whole.number(b, 4, "New", n >= 4)
    elseif krol.whole.counted and n ~= 1 and n ~= 4 then
        krol.whole.countError("rect_count", "a rectangle is made from four numbers or one rectangle, not %i", n)
    end
    -- (Given another rectangle, a copy of it: game 22 writes `Rect:New(Rect:New(...))`, as the original allows.)
    if isValue(l) and t == nil and l.left ~= nil then l, t, r, b = l.left, l.top, l.right, l.bottom end
    if krol.whole.on then l, t, r, b = krol.whole.nearest(l), krol.whole.nearest(t), krol.whole.nearest(r), krol.whole.nearest(b) end
    return krol.object({ left = l or 0, top = t or 0, right = r or 0, bottom = b or 0 }, Rect)
end
function Rect:LTWH(...)
    local l, t, w, h = ...
    -- (Games 28 to 32: given just two points, the place and the size. Games 29 to 32 make each of the four coordinates
    -- whole, halves away from zero, and add; game 28 adds them first, in single precision, and makes the sums whole the
    -- same way. Games 26 and 27 have only the four numbers.)
    -- (Game 28: given exactly two values, the second then the first checked as Points, else any count four numbers,
    -- each with Lua's own argument error, counted as Lua counts a method's arguments.)
    if krol.feature.rectLTWHArgsChecked then
        local n = select("#", ...)
        local given = { ... }
        local method = (debug.getinfo(1, "n") or {}).namewhat == "method"
        local function bad(i, want)
            KrolBoot.typeError(3, method and i or i + 1, "LTWH", want, given[i], i <= n)
        end
        if n == 2 then
            if debug.getmetatable(t) ~= Point then bad(2, KrolBoot.typeName("point", "Point")) end
            if debug.getmetatable(l) ~= Point then bad(1, KrolBoot.typeName("point", "Point")) end
        else
            for i = 1, 4 do
                if tonumber(given[i]) == nil then bad(i, "number") end
            end
            l, t, w, h = tonumber(l), tonumber(t), tonumber(w), tonumber(h)
        end
    end
    if krol.feature.rectLTWHFromPoints and w == nil and h == nil and type(l) ~= "number" and type(t) ~= "number" and l ~= nil and t ~= nil then
        local whole = KrolBoot.roundHalfAway
        if krol.feature.rectLTWHSingleSums then
            local function single(v)
                if v == 0 or v ~= v or v == math.huge or v == -math.huge then return v end
                local m, e = math.frexp(v)
                local x = m * 16777216
                local f = math.floor(x)
                local d = x - f
                if d > 0.5 or (d == 0.5 and f % 2 == 1) then f = f + 1 end
                return math.ldexp(f, e - 24)
            end
            local px, py = single(l.x), single(l.y)
            return Rect:New(whole(px), whole(py), whole(single(px + single(t.x))), whole(single(py + single(t.y))))
        end
        local x, y = whole(l.x), whole(l.y)
        return Rect:New(x, y, x + whole(t.x), y + whole(t.y))
    end
    -- (Where rectangles hold whole numbers (games 19 to 22 and the Dossier games), each of the four numbers is made
    -- whole before the width and height are added.)
    if krol.whole.on then
        l, t, w, h = krol.whole.nearest(l), krol.whole.nearest(t), krol.whole.nearest(w), krol.whole.nearest(h)
    end
    return Rect:New(l, t, l + w, t + h)
end
-- (By its four sides, as the original names it; game 01R's password puzzle makes one so.)
-- (Games 28 to 32: given just two points, the left top and the right bottom, each coordinate made whole, halves away
-- from zero.)
function Rect:LTRB(l, t, r, b)
    if krol.feature.rectLTWHFromPoints and r == nil and b == nil and type(l) ~= "number" and type(t) ~= "number" and l ~= nil and t ~= nil then
        local whole = KrolBoot.roundHalfAway
        return Rect:New(whole(l.x), whole(l.y), whole(t.x), whole(t.y))
    end
    return Rect:New(l, t, r, b)
end
function Rect:Contains(p, y)
    if p == nil then return false end
    local x = p
    -- (A point may be a plain table of x and y, as game 22's saved jigsaw pieces are: as `Offset` takes.)
    if isValue(p) or type(p) == "table" then x, y = p.x, p.y end
    return x >= self.left and x < self.right and y >= self.top and y < self.bottom
end
function Rect:Offset(dx, dy)
    if isValue(dx) or type(dx) == "table" then dx, dy = dx.x, dx.y end
    return Rect:New(self.left + dx, self.top + dy, self.right + dx, self.bottom + dy)
end
function Rect:Intersects(o) return o ~= nil and self.left < o.right and o.left < self.right and self.top < o.bottom and o.top < self.bottom end
-- (Games 27 to 31: `r:Clamp(p)`, the point p (or x, y) brought inside r: each part cut to a whole number toward
-- zero, then held between left and right (both kept) and between top and bottom; the answer a vector of the two,
-- its z 0 and its w 1.)
if krol.feature.rectClampVector then
    function Rect:Clamp(p, y)
        local x = p
        if isValue(p) or type(p) == "table" then x, y = p.x, p.y end
        local function cut(v)
            v = tonumber(v) or 0
            return v < 0 and math.ceil(v) or math.floor(v)
        end
        x, y = cut(x), cut(y)
        if x < self.left then x = self.left elseif x > self.right then x = self.right end
        if y < self.top then y = self.top elseif y > self.bottom then y = self.bottom end
        return Vector:New(x, y, 0, 1)
    end
end
-- (Games 29 to 32: `r:Align(to, h, v)`, a new rectangle of r's size moved so that its side or middle named by h
-- ("left", "center", "right") and by v ("top", "center", "bottom") meets the same of `to`: another rectangle, or
-- anything with x and y (a point, its parts made whole, halves away from zero). A middle is the left (top) plus half
-- the width (height), made whole the same way. Any other h or v is Lua's argument error with the game's own words, h
-- tested first.)
if krol.feature.rectAlign then
    local whole = KrolBoot.roundHalfAway
    local function bad(n, name)
        local method = (debug.getinfo(2, "n") or {}).namewhat == "method"
        local w = krol.program_text("rect", name)
        KrolBoot.argError(3, method and n - 1 or n, "Align", (w ~= nil and w ~= "") and w or "a side was expected")
    end
    function Rect:Align(to, h, v)
        local tx, ty, rect = nil, nil, debug.getmetatable(to) == Rect
        if not rect then tx, ty = KrolBoot.pointArg(to, nil) end
        local function mid(lo, hi) return whole(lo + 0.5 * (hi - lo)) end
        local dx, dy
        if h == "left" then dx = (rect and to.left or whole(tx)) - self.left
        elseif h == "center" then dx = (rect and mid(to.left, to.right) or whole(tx)) - mid(self.left, self.right)
        elseif h == "right" then dx = (rect and to.right or whole(tx)) - self.right
        else bad(3, "align_horizontal") end
        if v == "top" then dy = (rect and to.top or whole(ty)) - self.top
        elseif v == "center" then dy = (rect and mid(to.top, to.bottom) or whole(ty)) - mid(self.top, self.bottom)
        elseif v == "bottom" then dy = (rect and to.bottom or whole(ty)) - self.bottom
        else bad(4, "align_vertical") end
        return Rect:New(self.left + dx, self.top + dy, self.right + dx, self.bottom + dy)
    end
end
Rect.__eq =function(a, b) return a.left == b.left and a.top == b.top and a.right == b.right and a.bottom == b.bottom end
local emptyRect = Rect:New(0, 0, 0, 0)  -- (the engine's own, never handed to a script)
freshConstants(Rect, { empty = function() return Rect:New(0, 0, 0, 0) end })
-- The later games' moves of a rectangle, each giving a new one: of the same size with its middle, or its top left
-- corner, at a point; grown by an amount on every side (or across and down apart); and its two corners carried by a
-- transform, given back as two points. (The scripts set a piece's place so, and work out so where a moved piece lies;
-- the size is kept.)
function Rect:CenterSet(p, y)
    local x = p
    if type(p) ~= "number" then x, y = p.x, p.y end
    -- (Games 22 to 25 and 01R: the whole-number rectangle is shifted by the offset of the point from its middle, worked
    -- out in fractions and cut toward zero, so its size is kept exactly. Games 20, 21 and D02 the same; games 19 and
    -- D01 have no CenterSet.)
    if krol.whole.on then
        local dx = krol.whole.toward(x - (self.left + self.right) / 2)
        local dy = krol.whole.toward(y - (self.top + self.bottom) / 2)
        return Rect:New(self.left + dx, self.top + dy, self.right + dx, self.bottom + dy)
    end
    local w, h = self.right - self.left, self.bottom - self.top
    return Rect:New(x - w / 2, y - h / 2, x + w / 2, y + h / 2)
end
-- (Games 19 and D01 only, which alone among the games have this method (the same in both): a new rectangle of the same
-- size moved so that its middle, its left plus half its width and its top plus half its height each cut toward zero,
-- lies at the point, given as one value with x and y or as two numbers, each taken as a whole number cut toward zero.
-- The original's error for a value without x or y is the interpreter's here.)
if krol.feature.rectCenteredOn then
    function Rect:CenteredOn(p, y)
        local x = p
        if type(p) ~= "number" then x, y = p.x, p.y end
        x, y = krol.whole.toward(x), krol.whole.toward(y)
        local dx = x - (self.left + krol.whole.toward((self.right - self.left) / 2))
        local dy = y - (self.top + krol.whole.toward((self.bottom - self.top) / 2))
        return Rect:New(self.left + dx, self.top + dy, self.right + dx, self.bottom + dy)
    end
end
-- (And by the other corners, as the original names them: the corner named goes to the point, the size stays.)
-- (A new rectangle of the same size with that corner at the point, as game 22's corner moves make one, each side cut
-- toward zero there.)
function Rect:RightBottomSet(p, y)
    local x = p
    if type(p) ~= "number" then x, y = p.x, p.y end
    return Rect:New(krol.whole.toward(x - (self.right - self.left)), krol.whole.toward(y - (self.bottom - self.top)), krol.whole.toward(x), krol.whole.toward(y))
end
function Rect:RightTopSet(p, y)
    local x = p
    if type(p) ~= "number" then x, y = p.x, p.y end
    return Rect:New(krol.whole.toward(x - (self.right - self.left)), krol.whole.toward(y), krol.whole.toward(x), krol.whole.toward(y + self.bottom - self.top))
end
function Rect:LeftBottomSet(p, y)
    local x = p
    if type(p) ~= "number" then x, y = p.x, p.y end
    return Rect:New(krol.whole.toward(x), krol.whole.toward(y - (self.bottom - self.top)), krol.whole.toward(x + self.right - self.left), krol.whole.toward(y))
end
function Rect:LeftTopSet(p, y)
    local x = p
    if type(p) ~= "number" then x, y = p.x, p.y end
    return Rect:New(krol.whole.toward(x), krol.whole.toward(y), krol.whole.toward(x + self.right - self.left), krol.whole.toward(y + self.bottom - self.top))
end
-- (Whether two rectangles meet, and the part they share.)
function Rect:Intersect(o)
    if o == nil then return false, emptyRect end
    local l, t = math.max(self.left, o.left), math.max(self.top, o.top)
    local r, b = math.min(self.right, o.right), math.min(self.bottom, o.bottom)
    -- (Games 22 to 25 and 01R: a miss gives a new empty rectangle each time; games 19, 20, 21 and the Dossier games the
    -- same (their Intersect is game 22's).)
    if l >= r or t >= b then return false, krol.whole.on and Rect:New(0, 0, 0, 0) or emptyRect end
    return true, Rect:New(l, t, r, b)
end
function Rect:Expand(dx, dy)
    dx = tonumber(dx) or 0
    dy = tonumber(dy) or dx
    -- (Games 22 to 25, 01R and D01: one whole amount for all four sides; a second is not looked at. Games 20, 21 and
    -- D02 the same; game 19 has no Expand.)
    -- (The amount taken as a whole number as the Lua library converts one there, nearest, halves to the even one.)
    if krol.whole.on then dx = krol.whole.nearest(dx); dy = dx end
    return Rect:New(self.left - dx, self.top - dy, self.right + dx, self.bottom + dy)
end
-- (The rectangle carried by a matrix, as the box around its four corners: its left-top and right-bottom. The mosaic
-- lines a turned piece's left-top up with a tile's so, which only the box's corner does.)
function Rect:Transform(...)
    local m = ...
    local given = select("#", ...) > 0
    -- (The first Dossier game: only the left-top and right-bottom corners are carried, each part cut toward zero to a
    -- whole number, and one rectangle of them is given. Game 19 the same; in both each corner goes in singles through
    -- the drawing coordinate transform, as games 20, 21 and D02 carry theirs, so the parts are cut from singles.)
    if krol.feature.rectTransformTwoCorners then
        local l, t, r, b = self.left, self.top, self.right, self.bottom
        if getmetatable(m) == Matrix then
            local s = krol.single
            l, t = s(self.left * m.a + self.top * m.c + m.tx), s(self.left * m.b + self.top * m.d + m.ty)
            r, b = s(self.right * m.a + self.bottom * m.c + m.tx), s(self.right * m.b + self.bottom * m.d + m.ty)
        end
        local function cut(v) return v >= 0 and math.floor(v) or math.ceil(v) end
        return Rect:New(cut(l), cut(t), cut(r), cut(b))
    end
    -- (Games 20, 21 and D02: all four corners carried, in single precision, and the box around them, each side cut
    -- toward zero, given as one rectangle. Anything but a matrix is the Lua library's argument error for the game's
    -- matrix type.)
    if krol.feature.rectTransformBoxCut then
        if getmetatable(m) ~= Matrix then
            local info = debug.getinfo(1, "n")
            error(string.format("bad argument #%d to 'Transform' (%s expected, got %s)",
                                (info and info.namewhat == "method") and 1 or 2, KrolBoot.typeName("matrix", "Matrix"),
                                not given and "no value" or (isValue(m) and "userdata" or type(m))), 2)
        end
        local l, t, r, b
        for _, c in ipairs({ { self.left, self.top }, { self.right, self.top }, { self.left, self.bottom }, { self.right, self.bottom } }) do
            local x, y = c[1], c[2]
            if getmetatable(m) == Matrix then
                x, y = krol.single(c[1] * m.a + c[2] * m.c + m.tx), krol.single(c[1] * m.b + c[2] * m.d + m.ty)
            end
            l, t = l and math.min(l, x) or x, t and math.min(t, y) or y
            r, b = r and math.max(r, x) or x, b and math.max(b, y) or y
        end
        local function cut(v) return v >= 0 and math.floor(v) or math.ceil(v) end
        return Rect:New(cut(l), cut(t), cut(r), cut(b))
    end
    if getmetatable(m) ~= Matrix then return self.leftTop, self.rightBottom end
    local l, t, r, b
    local s = krol.feature.rectTransformVectors and krol.single or function(v) return v end
    for _, c in ipairs({ { self.left, self.top }, { self.right, self.top }, { self.left, self.bottom }, { self.right, self.bottom } }) do
        local x, y = s(c[1] * m.a + c[2] * m.c + m.tx), s(c[1] * m.b + c[2] * m.d + m.ty)
        l, t = l and math.min(l, x) or x, t and math.min(t, y) or y
        r, b = r and math.max(r, x) or x, b and math.max(b, y) or y
    end
    -- (Games 22 to 25 and 01R: each corner carried in single precision, the box's left-top and right-bottom given as
    -- vectors of three parts, x, y and 0.)
    if krol.feature.rectTransformVectors then return Vector:New(l, t, 0), Vector:New(r, b, 0) end
    return Point:New(l, t), Point:New(r, b)
end
-- (Games 19 and D01: their rectangles have none of the corner moves nor CenterSet, and game 19's no Expand.)
if krol.feature.rectNoCornerMoves then
    Rect.CenterSet, Rect.LeftTopSet, Rect.RightTopSet, Rect.LeftBottomSet, Rect.RightBottomSet = nil, nil, nil, nil, nil
end
if krol.feature.rectNoExpand then Rect.Expand = nil end
-- (The second Dossier game: `Print` answers the rectangle as text, its left, top, right and bottom and its width by its
-- height, in the game's own pattern from the package; a package made before the packager placed it: this project's
-- words.)
if krol.feature.rectPrint then
    function Rect:Print()
        local pattern = krol.program_text("rect-texts", "print")
        if pattern == nil or pattern == "" then pattern = "%d %d %d %d %d %d" end
        local l, t, r, b = self.left or 0, self.top or 0, self.right or 0, self.bottom or 0
        return string.format(pattern, l, t, r, b, r - l, b - t)
    end
end

-- (Up to four numbers: the scripts also use one for a color on its way from one to another.)
-- (A plain table, unlike the others: the scripts test for that too.)
Vector = {}
-- (Its parts are also read by number, 1 to 4: the scripts read a matrix's row so, `m[1][1]`.)
local vectorPart = { "x", "y", "z", "w" }
-- (Games 26 to 31: a part is read or written by any number the Lua library's integer check takes (a text holding one
-- too), 1 to 4, any other the game's argument error, its words from the package (packager rule "vector-errors"); r, g,
-- b and a name x, y, z and w. A part written is first taken by Lua's number check, a single.)
do
    local partsByNumber = krol.feature.managerFramework and not krol.feature.matrixScaleTurnMove
    local function partByNumber(k)
        local n = tonumber(k)
        if n == nil then return nil end
        local part = vectorPart[krol.whole.nearest(n)]
        -- (Krolmeister's own code, whose chunks are named with "=", reads any other number as nothing.)
        if part == nil and string.sub(tostring((debug.getinfo(3, "S") or {}).source), 1, 1) ~= "=" then
            local w = krol.program_text("vector-errors", "part_number")
            KrolBoot.argError(3, 2, "?", (w ~= nil and w ~= "") and w or "a vector's part is numbered 1 to 4")
        end
        return part
    end
    local colorPart = { r = "x", g = "y", b = "z", a = "w" }
    if partsByNumber then
        Vector.__newindex = function(v, k, value)
            if colorPart[k] == nil and type(k) ~= "number" and not (type(k) == "string" and tonumber(k) ~= nil) then
                rawset(v, k, value)
                return
            end
            if type(value) ~= "number" and not (type(value) == "string" and tonumber(value) ~= nil) then
                KrolBoot.typeError(2, 3, "?", "number", value, true)
            end
            local part = colorPart[k] or partByNumber(k)
            if part == nil then rawset(v, k, value) return end
            rawset(v, part, (KrolBoot.single or tonumber)(tonumber(value)))
        end
    end
    Vector.__index = function(v, k)
        local part = vectorPart[k]
        if part then return rawget(v, part) end
        if partsByNumber then
            part = colorPart[k] or partByNumber(k)
            if part then return rawget(v, part) end
        end
        -- (The second Dossier game: r, g, b and a name x, y, z and w; the length and its square go over x and y, and z too
        -- unless the vector is of two parts.)
        if krol.feature.vectorColorNamesCountedLength then
            local alias = ({ r = "x", g = "y", b = "z", a = "w" })[k]
            if alias then return rawget(v, alias) end
            if k == "len" or k == "length" or k == "lenSq" or k == "lengthSq" then
                local sq = v.x * v.x + v.y * v.y + (rawget(v, "krolParts") == 2 and 0 or v.z * v.z)
                return (k == "lenSq" or k == "lengthSq") and sq or math.sqrt(sq)
            end
        end
        -- (Its length, read as a field: the calligraphy brush measures its way so, and the net in the old baths finds the
        -- string nearest the pointer by `length`. Both names, and the squared ones, are among the original's names for a
        -- vector's fields; that the squared ones are the length squared is taken from their names.)
        -- (Games 26 to 31: over all four parts, the sum and the length each a single.)
        if krol.feature.vectorMadeWOne and (k == "len" or k == "length" or k == "lenSq" or k == "lengthSq") then
            local sq = krol.single(v.x * v.x + v.y * v.y + v.z * v.z + v.w * v.w)
            return (k == "lenSq" or k == "lengthSq") and sq or krol.single(math.sqrt(sq))
        end
        if k == "len" or k == "length" then return math.sqrt(v.x * v.x + v.y * v.y + v.z * v.z) end
        if k == "lenSq" or k == "lengthSq" then return v.x * v.x + v.y * v.y + v.z * v.z end
        return Vector[k]
    end
end
-- (The first Dossier game: a vector keeps the count of parts it was made with, 2, 3 or 4, which its Norm and Normalize
-- go by; one copied keeps the count of the one it was copied from; every answer the engine makes carries one too (see
-- `KrolBoot.countParts`). The original counts a vector's parts by the table's length at each use; the count is kept
-- from the making here, the same unless a script writes a part the vector was not made with (Krolmeister's
-- choice); a copy of a table that is not a vector is so counted by the parts it has.)
function Vector:New(x, y, z, w)
    local parts = nil
    local fromNumbers = type(x) == "number"
    if type(x) == "table" or type(x) == "userdata" then
        parts = getmetatable(x) == Vector and rawget(x, "krolParts") or nil
        x, y, z, w = x.x, x.y, x.z, x.w
        if parts == nil then parts = w ~= nil and 4 or z ~= nil and 3 or 2 end
    elseif krol.feature.vectorPartCount then
        parts = w ~= nil and 4 or z ~= nil and 3 or 2
    end
    -- (Games 26 to 31: a game script's vector of two or three numbers has w 1. Krolmeister's own code, whose chunks
    -- are named with "=", gives each vector it makes its w itself.)
    if w == nil and fromNumbers and krol.feature.vectorMadeWOne
        and string.sub(tostring((debug.getinfo(2, "S") or {}).source), 1, 1) ~= "=" then
        w = 1
    end
    local s = KrolBoot.single
    if s then x, y, z, w = s(x), s(y), s(z), s(w) end
    local v = setmetatable({ x = x or 0, y = y or 0, z = z or 0, w = w or 0 }, Vector)
    -- (Games 19 to 25, 01R and both Dossier games keep the count too, for their Norm and Normalize: see
    -- `KrolBoot.normalized`.)
    if krol.feature.vectorPartCount then v.krolParts = parts end
    return v
end
-- (Games 26 to 31: the origin's w is 1.)
freshConstants(Vector, { origin = function()
    if krol.feature.vectorMadeWOne then return Vector:New(0, 0, 0, 1) end
    return Vector:New(0, 0)
end })
-- A vector carried by a matrix: as a point ("coord") it is turned and moved, otherwise only turned (pachinko changes
-- its units so). (Games 22 to 25, 01R and D01: the way is "coord" or "normal", any other an error; the vector's first
-- three parts go through the matrix, and the answer is a new vector of three, its fourth part 0. The engine's matrices
-- are flat, so the third part comes through as it was. Games 19, 20 and 21 and the second Dossier game the same.)
function Vector:Transform(what, m)
    local read = krol.feature.vectorTransformWayChecked
    if read and what ~= "coord" and what ~= "normal" then error("a vector's transform must be coord or normal", 2) end
    if getmetatable(m) ~= Matrix then return Vector:New(self.x, self.y, self.z, read and 0 or self.w) end
    local x, y = self.x * m.a + self.y * m.c, self.x * m.b + self.y * m.d
    if what == "coord" then x, y = x + m.tx, y + m.ty end
    local v = Vector:New(x, y, self.z, read and 0 or self.w)
    if read then v.krolParts = 3 end
    return v
end
function Vector:Length() return math.sqrt(self.x * self.x + self.y * self.y) end
-- (The first Dossier game: `Norm` and `Normalize` are one function. The length is over x, y and z, never w; each part
-- is times one over it, the w of the answer 0; at no length x, y and z are not numbers. A vector of two parts (its
-- count kept from its making: see `Vector:New`) keeps its z 0 and its count. Games 22 to 25 and 01R give both names the
-- one function, as do games 19, 20 and 21 and the second Dossier game. Every answer of their vectors' arithmetic
-- carries a count (see `KrolBoot.countParts`).) (Games 26 to 31: the same one function for both names, over x, y and z,
-- w 0; but where x^2 + y^2 + z^2 is under 2^-46 the answer is (0, 0, 0). Each step in single precision: s = (x x + y y)
-- + z z;
-- r0 the reciprocal square root of s; r = (3 - (s r0) r0) (0.5 r0); the parts x r, y r, z r (see `KrolBoot.single`).
-- The original's r0 is the processor's own estimate, whose last bits differ between makers of processors: the exact
-- reciprocal square root stands for it here, the original itself varying by machine.)
function KrolBoot.normalized(self)
    local z = self.z or 0
    local parts = rawget(self, "krolParts")
    local two = parts == 2
    if two then z = 0 end
    if krol.feature.vectorNormSingleSteps then
        local f = krol.single
        local s = f(f(f(self.x * self.x) + f(self.y * self.y)) + f(z * z))
        if s < 2 ^ -46 then return Vector:New(0, 0, 0, 0) end
        local r0 = f(1 / math.sqrt(s))
        local r = f(f(3 - f(f(s * r0) * r0)) * f(0.5 * r0))
        return Vector:New(f(self.x * r), f(self.y * r), f(z * r), 0)
    end
    local sq = self.x * self.x + self.y * self.y + z * z
    local k = 1 / math.sqrt(sq)
    local v
    if k == math.huge then
        local nan = 0 / 0
        v = Vector:New(nan, nan, two and 0 or nan, 0)
    else
        v = Vector:New(self.x * k, self.y * k, z * k, 0)
    end
    v.krolParts = parts
    return v
end
function Vector:Norm()
    if krol.feature.vectorNormOneFunction then return KrolBoot.normalized(self) end
    local l = self:Length()
    if l == 0 then return Vector:New(0, 0) end
    return Vector:New(self.x / l, self.y / l)
end
-- (A new vector of length one the same way, as the original's `Normalize` gives it: measured over all four parts,
-- the vector itself left as it was. (Games 22 to 25, 01R and D01, games 19 to 21, the second Dossier game and games 26
-- to 31:
-- see `KrolBoot.normalized`. The plain way below is reached by no game: game 32 has no vector.)
function Vector:Normalize()
    if krol.feature.vectorNormOneFunction then return KrolBoot.normalized(self) end
    local l =math.sqrt(self.x * self.x + self.y * self.y + (self.z or 0) ^ 2 + (self.w or 0) ^ 2)
    if l == 0 then return Vector:New(0, 0, 0, 0) end
    return Vector:New(self.x / l, self.y / l, (self.z or 0) / l, (self.w or 0) / l)
end
-- (The vector bounced off a surface of the given normal, as the original's `Reflect` gives it: the vector less the
-- normal times twice their dot product, a new vector. Game 22's light puzzle bounces off mirrors so.)
function Vector:Reflect(n)
    local d = -2 * self:Dot(n)
    return KrolBoot.countParts(Vector:New(self.x + n.x * d, self.y + n.y * d, (self.z or 0) + (n.z or 0) * d, (self.w or 0) + (n.w or 0) * d), self, n)
end
-- (The first Dossier game: its vectors have no Reflect.)
if krol.feature.vectorNoReflect then Vector.Reflect = nil end
-- (The dot product: one of the original's names for a vector's fields; the scripts' grid helper compares two directions
-- by it.) (Games 22 to 25 and 01R: summed over the first vector's parts, so a four-part one's w counts. The engine's
-- vectors always hold four parts, a part not given being 0.)
function Vector:Dot(b)
    local d = self.x * b.x + self.y * b.y + (self.z or 0) * (b.z or 0)
    if krol.feature.vectorDotFourParts then d = d + (self.w or 0) * (b.w or 0) end
    -- (The second Dossier game: over the first vector's count of parts, unchecked.)
    if krol.feature.vectorDotByCount and rawget(self, "krolParts") == 4 then d = d + (self.w or 0) * (b.w or 0) end
    return d
end
-- (The first Dossier game: an answer of two vectors has the first one's count of parts, and two of different counts are
-- an error raised before the work; a number with a vector is made a vector of that vector's count, so the answer keeps
-- it. The error's words are the game's, from the package, the two counts filling them (a package made before the
-- packager placed them: this project's words). Game 19 the same.) (The second Dossier game: the counts are not checked;
-- an answer of two vectors has the larger count, the parts one lacks being 0; a number with a vector keeps the
-- vector's. Game 20, game 21 and games 22 to 25 and 01R the same.) (All of these: the answer's parts beyond its count
-- are 0, not worked: a vector of two parts divided by one of two has z and w 0, not 0 / 0.)
function KrolBoot.zeroBeyond(v)
    local n = rawget(v, "krolParts")
    if n == 2 then v.z, v.w = 0, 0 elseif n == 3 then v.w = 0 end
    return v
end
function KrolBoot.countParts(v, a, b)
    local larger = krol.feature.vectorCountLarger
    if not krol.feature.vectorCountChecked and not larger then return v end
    local va, vb = getmetatable(a) == Vector, getmetatable(b) == Vector
    if larger then
        local ca, cb = va and rawget(a, "krolParts") or nil, vb and rawget(b, "krolParts") or nil
        v.krolParts = (ca and cb) and math.max(ca, cb) or ca or cb
        return KrolBoot.zeroBeyond(v)
    end
    local first = va and rawget(a, "krolParts") or vb and rawget(b, "krolParts") or nil
    if va and vb and rawget(a, "krolParts") ~= rawget(b, "krolParts") then
        local words = krol.program_text("vector-errors", "dimensions")
        if words == nil or words == "" then words = "the two vectors have %d and %d parts" end
        error(string.format((string.gsub(words, "%%i", "%%d")), rawget(a, "krolParts") or 0, rawget(b, "krolParts") or 0), 3)
    end
    v.krolParts = first
    return KrolBoot.zeroBeyond(v)
end
-- (The first Dossier game: of two parts, x and y are negated and z and w are 0; of three, z too and w 0; else all four;
-- the count kept. The second Dossier game the same.)
Vector.__unm = function(a)
    local parts = krol.feature.vectorNegateByCount and rawget(a, "krolParts") or 4
    return KrolBoot.countParts(Vector:New(-a.x, -a.y, parts >= 3 and -a.z or 0, parts >= 4 and -a.w or 0), a)
end
Vector.__eq = function(a, b) return a.x == b.x and a.y == b.y and a.z == b.z and a.w == b.w end
-- (Games 19 and 20 and the two Dossier games: their vector type registers no `__eq`, so two vectors are equal only when
-- they are the same one, as Lua compares tables.)
if krol.feature.vectorNoEq then Vector.__eq = nil end
-- (Divided by a number, each part is: the calligraphy brush works out its speed so. By a vector, part by part, in
-- every game that has a vector: games 22 to 25 and 01R, games 19 to 21, the two Dossier games, games 26 to 31.) (Games
-- 19, 20 and 21: as the two Dossier games, game 19 checking the counts as the first, 20 and 21 not, as the second; each
-- with its own words.) (Games 26 to 31: a number by a vector the same error; a vector by a vector each of the
-- four parts, in singles; by anything else Lua's number check (its argument error, "number expected"); by a number each
-- part times one over the number, both in singles.) (The first Dossier game: a vector by a vector part by part, the
-- counts checked; a vector by a number each part; a number by a vector an error, its words the game's, from the
-- package, raised as the Lua library raises one (the script's place before the words); a vector by anything neither a
-- vector nor a number is the library's own "number expected" argument error.) (The second Dossier game: a number by a
-- vector the same error, its own words; the counts not checked, see `KrolBoot.countParts`.)
Vector.__div = function(a, b)
    local ndui = krol.feature.vectorDivideGameErrors
    if (ndui or krol.feature.vectorDivideSingles) and getmetatable(a) ~= Vector then
        local words = krol.program_text("vector-errors", "scalar_divide")
        error((words ~= nil and words ~= "") and words or "a number cannot be divided by a vector", 2)
    end
    if krol.feature.vectorDivideSingles and getmetatable(b) ~= Vector then
        local n = tonumber(b)
        if n == nil then KrolBoot.typeError(2, 2, "?", "number", b, true) end
        local f = krol.single
        local r = f(1 / f(n))
        return Vector:New(f(a.x * r), f(a.y * r), f(a.z * r), f(a.w * r))
    end
    if ndui and tonumber(b) == nil and getmetatable(b) ~= Vector then
        error(string.format("bad argument #2 to '?' (number expected, got %s)", type(b)), 2)
    end
    if getmetatable(b) ~= Vector and tonumber(b) ~= nil then b = tonumber(b) end
    if type(b) == "number" then return KrolBoot.countParts(Vector:New(a.x / b, a.y / b, (a.z or 0) / b, (a.w or 0) / b), a) end
    return KrolBoot.countParts(Vector:New(a.x / (b.x or 1), a.y / (b.y or 1), (a.z or 0) / (b.z or 1), (a.w or 0) / (b.w or 1)), a, b)
end
-- (Games 19, 20 and 21 and the second Dossier game the same as games 22 to 25 and 01R and the first Dossier game: each
-- operand is read by the vector reader, which raises the game's words for a value without the vector's metatable; the
-- type name is the vector's registered one (the package's "types" name where "vector-errors" gives none). Games 26 to
-- 31: both sides must be the game's vector, else Lua's own argument error ("ND.Vector expected"), the operand's place
-- as the argument.) (Games 22 to 25 and 01R and the first Dossier game: both sides of a vector's + and - must be
-- vectors; a number or a point there is a Lua error. Games 22 to 25 and 01R, and the first Dossier game: the game's
-- words with the value's place (1 or 2) and the vector's type name, both read from the package, raised as the Lua
-- library raises an error (the place of the script doing the arithmetic before the words: level 3 from here, 2 from the
-- metamethod). A package that does not place them gets this project's words.)
local function asVector(v, place)
    if krol.feature.vectorOperandTypeError and getmetatable(v) ~= Vector then
        KrolBoot.typeError(3, place, "?", KrolBoot.typeName("vector", "Vector"), v, true)
    end
    if krol.feature.vectorOperandWords and getmetatable(v) ~= Vector then
        local words, name = krol.program_text("vector-errors", "no_metatable"), krol.program_text("vector-errors", "vector_type")
        if name == nil or name == "" then name = krol.program_text("types", "vector") end
        if words ~= nil and words ~= "" and name ~= nil and name ~= "" then
            error(string.format((string.gsub(words, "%%i", "%%d")), place, name), 3)
        end
        error("a vector may only be added to or taken from a vector", 3)
    end
    if type(v) == "number" then return v, v, v, v end
    return v.x or 0, v.y or 0, v.z or 0, v.w or 0
end
Vector.__add = function(a, b)
    local ax, ay, az, aw = asVector(a, 1)
    local bx, by, bz, bw = asVector(b, 2)
    return KrolBoot.countParts(Vector:New(ax + bx, ay + by, az + bz, aw + bw), a, b)
end
Vector.__sub = function(a, b)
    local ax, ay, az, aw = asVector(a, 1)
    local bx, by, bz, bw = asVector(b, 2)
    return KrolBoot.countParts(Vector:New(ax - bx, ay - by, az - bz, aw - bw), a, b)
end
Vector.__mul = function(a, b)
    if type(a) == "number" then a, b = b, a end
    if type(b) == "number" then return KrolBoot.countParts(Vector:New(a.x * b, a.y * b, a.z * b, a.w * b), a) end
    -- (Games 22 to 25, 01R and 26 to 31: a vector times a vector is part by part, a vector.)
    if krol.feature.vectorTimesVectorParts then return Vector:New(a.x * (b.x or 0), a.y * (b.y or 0), (a.z or 0) * (b.z or 0), (a.w or 0) * (b.w or 0)) end
    -- (The first Dossier game: a vector times a vector is part by part, a vector of the first's count, the counts
    -- checked; a vector times anything neither a vector nor a number is the Lua library's own "number expected"
    -- argument error.)
    if krol.feature.vectorTimesVectorChecked then
        if getmetatable(a) ~= Vector or getmetatable(b) ~= Vector then
            error(string.format("bad argument #2 to '?' (number expected, got %s)", type(getmetatable(a) ~= Vector and a or b)), 2)
        end
        return KrolBoot.countParts(Vector:New(a.x * b.x, a.y * b.y, (a.z or 0) * (b.z or 0), (a.w or 0) * (b.w or 0)), a, b)
    end
    -- (The second Dossier game: part by part, the larger count; a vector times anything neither a vector nor a number
    -- gives nothing.)
    if krol.feature.vectorTimesVectorLarger then
        if getmetatable(a) ~= Vector or getmetatable(b) ~= Vector then return nil end
        return KrolBoot.countParts(Vector:New(a.x * b.x, a.y * b.y, (a.z or 0) * (b.z or 0), (a.w or 0) * (b.w or 0)), a, b)
    end
    return a.x * b.x + a.y * b.y
end
-- (The second Dossier game: `Cross` needs two vectors of three parts, else an argument error in the game's own words,
-- raised by Lua's own argument error on argument 1: called as a method, `v:Cross(b)`, Lua counts the vector as no
-- argument and so says the call was made on a bad self; called with a dot, it names argument 1 of 'Cross' (or of
-- whatever name the call used). It answers three parts; `Lerp(b, t)` holds t to 0..1 and answers a + (b - a) t, of the
-- larger count.)
if krol.feature.vectorCrossLerp then
    function Vector:Cross(b)
        if rawget(self, "krolParts") ~= 3 or getmetatable(b) ~= Vector or rawget(b, "krolParts") ~= 3 then
            local words = krol.program_text("vector-errors", "cross_3d")
            local why = (words ~= nil and words ~= "") and words or "two vectors of three parts are needed"
            local info = debug.getinfo(1, "n") or {}
            if info.namewhat == "method" then
                error(string.format("calling '%s' on bad self (%s)", tostring(info.name or "?"), why), 2)
            end
            error(string.format("bad argument #1 to '%s' (%s)", tostring(info.name or "?"), why), 2)
        end
        local v = Vector:New(self.y * b.z - self.z * b.y, self.z * b.x - self.x * b.z, self.x * b.y - self.y * b.x, 0)
        v.krolParts = 3
        return v
    end
    function Vector:Lerp(b, t)
        t = math.max(0, math.min(1, tonumber(t) or 0))
        return KrolBoot.countParts(Vector:New(self.x + (b.x - self.x) * t, self.y + (b.y - self.y) * t,
            (self.z or 0) + ((b.z or 0) - (self.z or 0)) * t, (self.w or 0) + ((b.w or 0) - (self.w or 0)) * t), self, b)
    end
end
-- (Opacity first, then red, green and blue, each 0 to 255: taken from how the scripts' fades count.) (Its `number` is
-- the four in one, opacity highest: the strings puzzle keys its regions by it. Two are equal when their numbers are.)
-- (Games 22 to 25 and 01R: a color is one 32-bit word, opacity highest, and `number` is that word read as a signed
-- whole number, below zero with an opacity of 128 or more. The first Dossier game's color has no `number`: asking it is
-- an error there. Games 20 and 21 and the second Dossier game as games 22 to 25 and 01R, game 19 as the first Dossier
-- game. Games 26 to 32 as games 22 to 25 and 01R.)
Color = valueType({ number = function(c)
    if krol.feature.colorNoNumber then error("a color has no number", 2) end
    local n = ((c.a * 256 + c.r) * 256 + c.g) * 256 + c.b
    if krol.feature.colorNumberWord or KrolBoot.forFramework ~= nil then
        n = ((math.floor(c.a) % 256) * 16777216 + (math.floor(c.r) % 256) * 65536 + (math.floor(c.g) % 256) * 256 + math.floor(c.b) % 256)
        if n >= 2147483648 then n = n - 4294967296 end
    end
    return n
end })
-- (colorFromOneValue: one value alone is the whole color: a number is the 32-bit word, opacity highest, then red,
-- green and blue; a color is copied.)
function Color:New(a, r, g, b)
    if krol.feature.colorFromOneValue and a ~= nil and r == nil and g == nil and b == nil then
        if type(a) == "number" then
            local n = math.floor(a) % 4294967296
            return krol.object({ a = math.floor(n / 16777216) % 256, r = math.floor(n / 65536) % 256,
                g = math.floor(n / 256) % 256, b = n % 256 }, Color)
        else
            return krol.object({ a = a.a, r = a.r, g = a.g, b = a.b }, Color)
        end
    end
    return krol.object({ a = a or 255, r = r or 0, g = g or 0, b = b or 0 }, Color)
end
Color.__eq = function(x, y) return x.a == y.a and x.r == y.r and x.g == y.g and x.b == y.b end

