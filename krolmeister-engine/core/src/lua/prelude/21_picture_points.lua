-- Part of the Krolmeister Project (2019-2026).
-- ── pictures read point by point ──────────────────────────────────────────
-- A picture to be read point by point (games 22 to 25 and 01R's `Ref`: the strings puzzle finds which colored region a
-- cut is in, the calligraphy marks a brush stroke). As the scripts use it:
-- - `Ref:New{ref = picture, mode = "clamp"}`, or `Ref:New{}` and then `:Add(picture, tree, rect)` to lay a picture
--   (a screenshot) in it with its top left corner at the rectangle's;
-- - `:SampleArea(rect)` gives how many points of each color lie in the rectangle, a table keyed by colors;
-- - `:Difference{source, before, beforeRect, beforeColor, after, afterRect, afterColor, tolerance}` compares, over
--   the part `source` of this picture (a stroke's solution: the stroke in one color on paper of another), two
--   other pictures, the paper before and the paper drawn on, each from its rectangle's top left corner; it gives
--   `beforePass`, `beforeFail`, `afterPass`, `afterFail`.
-- How it compares: where the solution shows `beforeColor` (the paper), a point passes if the drawn paper is there still as
-- it was; where it shows `afterColor` (the stroke), a point passes if it is no longer as it was; points of other
-- colors count for neither; "as it was" is every channel within the tolerance; "clamp" reads a point outside
-- the picture at its nearest edge, and otherwise such a point is see-through black; of pictures laid in one, the
-- last laid is read where they overlap.
Ref = {}
local RefMeta = { __index = Ref }
KrolBoot.refMeta = RefMeta
-- (Game 20: a Ref's `mode` is "clamp" (also when not given) or "wrap", any other word the library's argument error with
-- the game's words (from the package; a package made before the packager placed them: this project's); its
-- `borderColor` (opacity 127 and white when not given) is the color outside every layer;
-- `ref`, given, is laid as with `Add` and an empty rectangle. `Add(name, rect)` lays the picture over the rectangle
-- (an empty one: the picture's own size at the corner) and answers yes, unless the rectangle meets a layer already
-- laid: then it answers no and lays nothing, so the layers never overlap. `Remove(rect)` takes away the layer laid
-- over an equal rectangle and answers whether there was one. A point is taken from the layer whose rectangle holds it
-- (the point cut to whole numbers), the place within it wrapped round or held to the picture's edges by the mode;
-- outside every layer, the border color. `IsAt(point, color)` answers whether that color is the given one exactly,
-- `IsOpaqueAt(point)` whether its opacity is not 0. Other games keep the Ref below.)
local function refLayer(name, x, y)
    local w, h = krol.image_size(name)
    if w == nil then krol.fallback("lua.ref.picture_missing", tostring(name)) end
    return { name = name, x = x or 0, y = y or 0, w = w or 0, h = h or 0 }
end
function Ref:New(c)
    c = type(c) == "table" and c or {}
    if krol.feature.refLayersBordered then
        local mode = c.mode == nil and "clamp" or c.mode
        if mode ~= "clamp" and mode ~= "wrap" then
            local words = krol.program_text("ref-errors", "mode")
            if words == nil or words == "" then words = "the Ref mode '%s' is neither clamp nor wrap" end
            error("bad argument #1 to 'New' (" .. string.format(words, tostring(mode)) .. ")", 2)
        end
        local b = c.borderColor
        local ref = setmetatable({ layers = {}, mode = mode, border = isValue(b) and { b.a, b.r, b.g, b.b } or { 127, 255, 255, 255 } }, RefMeta)
        if c.ref ~= nil then ref:Add(c.ref) end
        return ref
    end
    local ref = setmetatable({ layers = {}, mode = c.mode }, RefMeta)
    if type(c.ref) == "string" and c.ref ~= "" then ref.layers[1] = refLayer(c.ref) end
    return ref
end
function KrolBoot.refRect(rect)
    if not isValue(rect) or rect.right <= rect.left or rect.bottom <= rect.top then return nil end
    return rect.left, rect.top, rect.right, rect.bottom
end
function Ref:Add(name, tree, at)
    if krol.feature.refLayersBordered then
        if type(name) ~= "string" then return false end
        local layer = refLayer(name)
        local l, t, r, b = KrolBoot.refRect(tree)
        if l == nil then l, t, r, b = 0, 0, layer.w, layer.h end
        for _, held in ipairs(self.layers) do
            if l < held.right and held.x < r and t < held.bottom and held.y < b and l < r and t < b then return false end
        end
        layer.x, layer.y, layer.right, layer.bottom = l, t, r, b
        self.layers[#self.layers + 1] = layer
        return true
    end
    if type(name) ~= "string" then return end
    local x, y = 0, 0
    if isValue(at) then x, y = at.left, at.top end
    self.layers[#self.layers + 1] = refLayer(name, x, y)
end
if krol.feature.refLayersBordered then
    function Ref:Remove(rect)
        if not isValue(rect) then return false end
        for i, held in ipairs(self.layers) do
            if held.right ~= nil and held.x == rect.left and held.y == rect.top and held.right == rect.right and held.bottom == rect.bottom then
                table.remove(self.layers, i)
                return true
            end
        end
        return false
    end
end
function KrolBoot.borderedPixel(ref, x, y)
    x = x >= 0 and math.floor(x) or math.ceil(x)
    y = y >= 0 and math.floor(y) or math.ceil(y)
    for _, layer in ipairs(ref.layers) do
        if x >= layer.x and x < layer.right and y >= layer.y and y < layer.bottom then
            local px, py = x - layer.x, y - layer.y
            if layer.w <= 0 or layer.h <= 0 then return 0, 0, 0, 0 end
            if ref.mode == "wrap" then
                if px < 0 then px = px + layer.w end
                if py < 0 then py = py + layer.h end
                px, py = math.fmod(px, layer.w), math.fmod(py, layer.h)
            else
                px = math.max(0, math.min(layer.w - 1, px))
                py = math.max(0, math.min(layer.h - 1, py))
            end
            -- (Game 20: the Ref reads its picture's own points as loaded with no key color.)
            local a, r, g, b = krol.image_pixel(layer.name, px, py, true)
            if a then return a, r, g, b end
            return 0, 0, 0, 0
        end
    end
    local c = ref.border
    return c[1], c[2], c[3], c[4]
end
local function refPixel(ref, x, y)
    if ref.border then return KrolBoot.borderedPixel(ref, x, y) end
    local layers = ref.layers
    for i = #layers, 1, -1 do
        local layer = layers[i]
        if layer.w > 0 then
            local px, py = math.floor(x - layer.x), math.floor(y - layer.y)
            if ref.mode == "clamp" then
                px = math.max(0, math.min(layer.w - 1, px))
                py = math.max(0, math.min(layer.h - 1, py))
            end
            if px >= 0 and py >= 0 and px < layer.w and py < layer.h then
                local a, r, g, b = krol.image_pixel(layer.name, px, py)
                if a then return a, r, g, b end
            end
        end
    end
    return 0, 0, 0, 0
end
-- (`:At(point)`: the color at a point, as the original's `Ref` answers; game 25's Number Frenzy finds the slot
-- under the pointer by it.)
function Ref:At(p)
    if not isValue(p) and type(p) ~= "table" then return Color:New(0, 0, 0, 0) end
    local a, r, g, b = refPixel(self, tonumber(p.x) or 0, tonumber(p.y) or 0)
    return Color:New(a, r, g, b)
end
-- (Game 20's `IsAt` and `IsOpaqueAt`, see `krol.feature.refLayersBordered`.)
if krol.feature.refLayersBordered then
    function Ref:IsAt(p, color)
        if not isValue(p) and type(p) ~= "table" then return false end
        local a, r, g, b = refPixel(self, tonumber(p.x) or 0, tonumber(p.y) or 0)
        return isValue(color) and color.a == a and color.r == r and color.g == g and color.b == b or false
    end
    function Ref:IsOpaqueAt(p)
        if not isValue(p) and type(p) ~= "table" then return false end
        local a = refPixel(self, tonumber(p.x) or 0, tonumber(p.y) or 0)
        return a ~= 0
    end
end
-- (Game 19 and the first Dossier game: a Ref is one picture and a way of reading past its edges, `Ref:New(name, mode)`:
-- "wrap" reads round, "clamp" (any capitals, and no mode at all) holds to the nearest edge, and any other word holds to
-- the edge for a point but leaves the points past the edges out of an area's matches. A point is read at its place
-- cut toward zero, from the picture as its file has it, with no key color (opacity 255 where the file has no alpha).
-- `At(point)` gives its color, `IsAt(point, color)` whether it is that color exactly, `IsOpaqueAt(point)` whether its
-- opacity is not 0; `IsInArea(point, color, size)` and `IsOpaqueInArea(point, size)` the share of the square `size`
-- points across round the point (from the point less half the size, cut toward zero) that is that color, or not
-- see-through: matches over all the square's points. Game 19's jetpack map moves only onto the colors it allows, and its
-- tangram takes up a piece only where the piece is drawn.)
if krol.feature.refPictureAndMode then
    local function cut(v)
        v = tonumber(v) or 0
        return v >= 0 and math.floor(v) or math.ceil(v)
    end
    local WRAP, CLAMP, DISMISS = 0, 1, 2
    function Ref:New(...)
        local name, mode = ...
        local how = CLAMP
        if select("#", ...) >= 2 then
            local word = string.lower(tostring(mode))
            how = word == "clamp" and CLAMP or word == "wrap" and WRAP or DISMISS
        end
        local w, h = krol.image_size(tostring(name))
        if w == nil then krol.fallback("lua.ref.picture_missing", tostring(name)) end
        return setmetatable({ layers = {}, picture = tostring(name), how = how, w = w or 0, h = h or 0 }, RefMeta)
    end
    local function pictureAt(ref, x, y)
        local w, h = ref.w, ref.h
        if w <= 0 or h <= 0 then return 0, 0, 0, 0 end
        if ref.how == WRAP then
            while x < 0 do x = x + w end
            while y < 0 do y = y + h end
            x, y = x % w, y % h
        else
            x = math.max(0, math.min(w - 1, x))
            y = math.max(0, math.min(h - 1, y))
        end
        local a, r, g, b = krol.image_pixel(ref.picture, x, y, true)
        if a then return a, r, g, b end
        return 0, 0, 0, 0
    end
    local function same(a, r, g, b, color)
        return isValue(color) and color.a == a and color.r == r and color.g == g and color.b == b
    end
    function Ref:At(p)
        if not isValue(p) and type(p) ~= "table" then return Color:New(0, 0, 0, 0) end
        return Color:New(pictureAt(self, cut(p.x), cut(p.y)))
    end
    function Ref:IsAt(p, color)
        if not isValue(p) and type(p) ~= "table" then return false end
        local a, r, g, b = pictureAt(self, cut(p.x), cut(p.y))
        return same(a, r, g, b, color) or false
    end
    function Ref:IsOpaqueAt(p)
        if not isValue(p) and type(p) ~= "table" then return false end
        return (pictureAt(self, cut(p.x), cut(p.y))) ~= 0
    end
    local function share(ref, p, size, test)
        local n = cut(size)
        local half = n >= 0 and math.floor(n / 2) or math.ceil(n / 2)
        local x0, y0 = cut(p.x) - half, cut(p.y) - half
        local total, matched = 0, 0
        for y = y0, y0 + n - 1 do
            for x = x0, x0 + n - 1 do
                total = total + 1
                local outside = x < 0 or y < 0 or x >= ref.w or y >= ref.h
                if not (ref.how == DISMISS and outside) and test(pictureAt(ref, x, y)) then matched = matched + 1 end
            end
        end
        return matched / total
    end
    function Ref:IsInArea(p, color, size)
        if not isValue(p) and type(p) ~= "table" then return 0 end
        return share(self, p, size, function(a, r, g, b) return same(a, r, g, b, color) end)
    end
    function Ref:IsOpaqueInArea(p, size)
        if not isValue(p) and type(p) ~= "table" then return 0 end
        return share(self, p, size, function(a) return a ~= 0 end)
    end
end
function Ref:SampleArea(area)
    local found, colors = {}, {}
    if not isValue(area) then return found end
    for y = math.floor(area.top), math.ceil(area.bottom) - 1 do
        for x = math.floor(area.left), math.ceil(area.right) - 1 do
            local a, r, g, b = refPixel(self, x, y)
            local n = ((a * 256 + r) * 256 + g) * 256 + b
            local color = colors[n]
            if not color then
                color = Color:New(a, r, g, b)
                colors[n] = color
                found[color] = 0
            end
            found[color] = found[color] + 1
        end
    end
    return found
end
-- (Games 22 to 25 and 01R, as game 23 does: every field is needed, or it is an error; the three rectangles are of
-- one size, and each picture has one part that holds its rectangle. The solution's point is matched to the two
-- colors exactly, red, green and blue (its opacity not looked at); a point has changed where the blue of the paper
-- before and the paper after differ, three times over, by more than the tolerance. Where the solution shows the
-- color before, an unchanged point passes; where it shows the color after, a changed one does.)
function KrolBoot.strictDifference(self, c)
    if type(c) ~= "table" then error("Ref:Difference needs a table", 3) end
    for _, f in ipairs({ "beforeRect", "afterRect", "source", "before", "after", "beforeColor", "afterColor", "tolerance" }) do
        if c[f] == nil then error("Ref:Difference needs the field " .. f, 3) end
    end
    local s, br, ar = c.source, c.beforeRect, c.afterRect
    local w, h = s.right - s.left, s.bottom - s.top
    if br.right - br.left ~= w or ar.right - ar.left ~= w then error("Ref:Difference's rectangles differ in width", 3) end
    if br.bottom - br.top ~= h or ar.bottom - ar.top ~= h then error("Ref:Difference's rectangles differ in height", 3) end
    local function oneHolding(ref, o)
        local n = 0
        for _, layer in ipairs(type(ref) == "table" and ref.layers or {}) do
            if o.left >= layer.x and o.top >= layer.y and o.right <= layer.x + layer.w and o.bottom <= layer.y + layer.h then n = n + 1 end
        end
        if n ~= 1 then error("Ref:Difference's rectangle is not within one picture", 4) end
    end
    oneHolding(self, s)
    oneHolding(c.before, br)
    oneHolding(c.after, ar)
    local tol = tonumber(c.tolerance) or 0
    local bc, ac = c.beforeColor, c.afterColor
    local results = { beforePass = 0, beforeFail = 0, afterPass = 0, afterFail = 0 }
    for dy = 0, math.ceil(h) - 1 do
        for dx = 0, math.ceil(w) - 1 do
            local _, sr, sg, sb = refPixel(self, s.left + dx, s.top + dy)
            local _, _, _, pb = refPixel(c.before, br.left + dx, br.top + dy)
            local _, _, _, qb = refPixel(c.after, ar.left + dx, ar.top + dy)
            local changed = math.abs(pb - qb) * 3 > tol
            if sr == bc.r and sg == bc.g and sb == bc.b then
                if changed then results.beforeFail = results.beforeFail + 1 else results.beforePass = results.beforePass + 1 end
            elseif sr == ac.r and sg == ac.g and sb == ac.b then
                if changed then results.afterPass = results.afterPass + 1 else results.afterFail = results.afterFail + 1 end
            end
        end
    end
    return results
end
function Ref:Difference(c)
    if krol.feature.refDifferenceStrict then return KrolBoot.strictDifference(self, c) end
    local results = { beforePass = 0, beforeFail = 0, afterPass = 0, afterFail = 0 }
    if type(c) ~= "table" or not isValue(c.source) then return results end
    local tol = tonumber(c.tolerance) or 0
    local function near(a1, r1, g1, b1, a2, r2, g2, b2)
        return math.abs(a1 - a2) <= tol and math.abs(r1 - r2) <= tol and math.abs(g1 - g2) <= tol and math.abs(b1 - b2) <= tol
    end
    local bc, ac = c.beforeColor, c.afterColor
    local before, after = c.before, c.after
    local bx, by = isValue(c.beforeRect) and c.beforeRect.left or 0, isValue(c.beforeRect) and c.beforeRect.top or 0
    local ax, ay = isValue(c.afterRect) and c.afterRect.left or 0, isValue(c.afterRect) and c.afterRect.top or 0
    local s = c.source
    for dy = 0, math.ceil(s.bottom - s.top) - 1 do
        for dx = 0, math.ceil(s.right - s.left) - 1 do
            local sa, sr, sg, sb = refPixel(self, s.left + dx, s.top + dy)
            local paper = isValue(bc) and near(sa, sr, sg, sb, bc.a, bc.r, bc.g, bc.b)
            local stroke = not paper and isValue(ac) and near(sa, sr, sg, sb, ac.a, ac.r, ac.g, ac.b)
            if paper or stroke then
                local same = false
                if type(before) == "table" and type(after) == "table" then
                    local pa, pr, pg, pb = refPixel(before, bx + dx, by + dy)
                    local qa, qr, qg, qb = refPixel(after, ax + dx, ay + dy)
                    same = near(pa, pr, pg, pb, qa, qr, qg, qb)
                end
                if paper then
                    if same then results.beforePass = results.beforePass + 1 else results.beforeFail = results.beforeFail + 1 end
                else
                    if same then results.afterFail = results.afterFail + 1 else results.afterPass = results.afterPass + 1 end
                end
            end
        end
    end
    return results
end

-- (Whether there is a saved game of that name: the scripts ask before making or renaming a player.)
function Save:Exists(name) return type(name) == "string" and (krol.save_read("player-" .. name) or "") ~= "" end
Inventory = named("item")

local function sceneScript(name)
    -- (In small letters, as the game's own scripts write scene names when they test them.)
    if type(name) == "number" then return "s" .. tostring(math.floor(name)) end
    return tostring(name)
end

