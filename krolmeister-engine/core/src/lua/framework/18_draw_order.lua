-- Part of the Krolmeister Project (2019-2026).
-- The drawing order of a stream's records: each node puts its draw in its parent's list keyed by its own z, the list
-- kept stable by z in the order added, and the drawing walks the tree, each level from the farthest. So an attached
-- record lies at its parent's place among the parent's siblings, and only within the parent by its own z: a transformer
-- at z -10 keeps its children (a dialog at z 10, say) behind a film at z 0 of the same scene. Each entry is ordered by
-- the path of (z, order made) from the record attached to none down to it, a parent before its own children; the
-- summary lies behind all. The pointer's walks go the same tree from the nearest (`ui.list`), so the farthest-first
-- order reversed.
-- (A record's draw-order key: its stream's share first, then (z, order made) of each record from the one attached to
-- none down to it; for the key passes keyZ in place of z.)
function KrolBoot.drawOrderKey(r, share, byKey)
    local path, depth = {}, 0
    while r ~= nil and depth < 32 do
        local z = byKey and KrolBoot.keyDepth(r) or (r.kind == "Summary" and -1e9 or tonumber(r.z) or 0)
        table.insert(path, 1, { z, r.madeOrder or 0 })
        r = r.attachedTo and krol.backing(r.attachedTo) or nil
        depth = depth + 1
    end
    table.insert(path, 1, { share or 0, 0 })
    return path
end
-- (Whether path a lies farther than path b.)
function KrolBoot.farther(pa, pb)
    for i = 1, math.min(#pa, #pb) do
        local x, y = pa[i], pb[i]
        if x[1] ~= y[1] then return x[1] < y[1] end
        if x[2] ~= y[2] then return x[2] < y[2] end
    end
    return #pa < #pb
end
function KrolBoot.treeOrder(st, shown)
    for _, e in ipairs(shown) do e.orderKey = KrolBoot.drawOrderKey(e.r, 0) end
    table.sort(shown, function(a, b)
        if a.orderKey ~= nil and #a.orderKey == #b.orderKey then
            local same = true
            for i = 1, #a.orderKey do
                if a.orderKey[i][1] ~= b.orderKey[i][1] or a.orderKey[i][2] ~= b.orderKey[i][2] then same = false break end
            end
            if same then return a.n < b.n end
        end
        return KrolBoot.farther(a.orderKey, b.orderKey)
    end)
end

-- `DrawRect(rect, c1 [, c2, c3, c4])`, an override's, inside its Render: the rectangle carried by the record's
-- transform, filled at once, each color's alpha scaled by the record's. With c2, c3 or c4 given (each missing one c1),
-- as in game 31: a strip of two triangles, (left-top, right-top, left-bottom) in c1, c2, c3 and (right-top,
-- left-bottom, right-bottom) in c2, c3, c4, each blending its corners, drawn by DrawTri.
-- (A turned rectangle of one color is filled as two triangles.)
function Methods:DrawRect(rect, c1, c2, c3, c4)
    local r = krol.backing(self)
    if rect == nil or type(c1) ~= "userdata" then return end
    if c2 ~= nil or c3 ~= nil or c4 ~= nil then
        c2, c3, c4 = c2 or c1, c3 or c1, c4 or c1
        local lt, rt = { x = rect.left, y = rect.top }, { x = rect.right, y = rect.top }
        local lb, rb = { x = rect.left, y = rect.bottom }, { x = rect.right, y = rect.bottom }
        Methods.DrawTri(self, lt, rt, lb, c1, c2, c3)
        Methods.DrawTri(self, rt, lb, rb, c2, c3, c4)
        return
    end
    local a = alphaOf(r, c1.a)
    local m = isMatrix(r.transform) and r.transform or Matrix.identity
    local function at(x, y) return Point:New(x * m.a + y * m.c + m.tx, x * m.b + y * m.d + m.ty) end
    if m.b == 0 and m.c == 0 then
        local p, q = at(rect.left, rect.top), at(rect.right, rect.bottom)
        krol.fill(math.min(p.x, q.x), math.min(p.y, q.y), math.max(p.x, q.x), math.max(p.y, q.y), c1.r or 0, c1.g or 0, c1.b or 0, a)
        return
    end
    local color = Color:New(a, c1.r, c1.g, c1.b)
    local lt, rt, lb, rb = at(rect.left, rect.top), at(rect.right, rect.top), at(rect.left, rect.bottom), at(rect.right, rect.bottom)
    Draw:Tri(lt, rt, lb, color)
    Draw:Tri(rt, rb, lb, color)
end
-- `DrawLine(p1, p2, color)`, `DrawTri(p1, p2, p3, c1 [, c2, c3])` (a corner not given a color takes c1's, the colors
-- blended across) and `DrawCircle({ center = p, radius = r }, color)` (its outline: 20 points round it, at i/19 of the
-- whole turn for i from 0 to 19, joined by 19 lines; anything but such a table is an error of the original's), an
-- override's, inside its Render: carried by the record's transform, drawn at once, each color's alpha scaled by the
-- record's, by the prelude's own lines and triangles.
local function placedPoint(m, p) return Point:New(p.x * m.a + p.y * m.c + m.tx, p.x * m.b + p.y * m.d + m.ty) end
local function scaledColor(r, c)
    if type(c) ~= "userdata" then return nil end
    return Color:New(alphaOf(r, c.a), c.r or 0, c.g or 0, c.b or 0)
end
function Methods:DrawLine(p1, p2, color)
    local r = krol.backing(self)
    local c = scaledColor(r, color)
    if p1 == nil or p2 == nil or c == nil then return end
    local m = isMatrix(r.transform) and r.transform or Matrix.identity
    Draw:Line(placedPoint(m, p1), placedPoint(m, p2), c)
end
function Methods:DrawTri(p1, p2, p3, c1, c2, c3)
    local r = krol.backing(self)
    local first = scaledColor(r, c1)
    if p1 == nil or p2 == nil or p3 == nil or first == nil then return end
    local m = isMatrix(r.transform) and r.transform or Matrix.identity
    Draw:Tri(placedPoint(m, p1), placedPoint(m, p2), placedPoint(m, p3), first, scaledColor(r, c2) or first, scaledColor(r, c3) or first)
end
function Methods:DrawCircle(circle, color)
    if type(circle) ~= "table" or circle.center == nil or circle.radius == nil then programError("override", "not_circle", 3) end
    local r = krol.backing(self)
    local c = scaledColor(r, color)
    if c == nil then return end
    local m = isMatrix(r.transform) and r.transform or Matrix.identity
    local p0, rad = circle.center, tonumber(circle.radius) or 0
    local last = nil
    for i = 0, 19 do
        local a = i / 19 * 2 * math.pi
        local p = placedPoint(m, { x = p0.x + rad * math.cos(a), y = p0.y + rad * math.sin(a) })
        if last then Draw:Line(last, p, c) end
        last = p
    end
end

