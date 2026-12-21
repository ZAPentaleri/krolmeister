-- Part of the Krolmeister Project (2019-2026).
-- ── screenshots ───────────────────────────────────────────────────────────
-- A screenshot: a part of the screen, in the figures of whatever is being drawn, kept as a picture under a new name,
-- which is given back; it is drawn by that name (the scripts name the "LOADSAVE" tree for it), and kept with the
-- game's kept things under the name, so that `Save:Data(name, nil)` deletes it. In games 21, 22 and 26 to 32: the
-- picture is of what is drawn so far in the frame (the frame's render target copied as it stands, what is waiting to be
-- drawn sent first); the part is required, a rectangle (anything else the Lua library's argument error for the game's
-- rectangle type); the name the milliseconds the computer has run and "_SSPIC" (so made for games 22 to 25 and 01R, see
-- `LuaGame::keepCapture`; elsewhere a name of Krolmeister's own, which the scripts only keep and hand back). Games 26
-- to 32 take two whole numbers more, the picture's width and height (each the Lua library's whole-number check), and
-- the part is scaled to that size. Only games 22 to 25 and 01R have `Save:GetScreenshotNames`, listing the names there
-- are.
-- (Games 19 and 20 and the Dossier games: no script takes a screenshot.)
-- (Games 26 to 32: the frame's whole render target is copied, at the game's own figures, and the part, its four whole
-- numbers, is loaded into a picture of the size asked by the surface loader of the Direct3D helper they use
-- (d3dx9_33), with its triangle filter and no other flag. A part of the size asked is copied as it is; any other size
-- goes through that triangle filter, which `krol.triangle_scaled` works. Games 26 to 32 make their Direct3D device
-- without FPU_PRESERVE, so the helper works in single precision.)
function KrolBoot.shotScaled(l, t, r, b, w, h)
    l, t, r, b = math.floor(l), math.floor(t), math.floor(r), math.floor(b)
    local k = view.s
    if r <= l or b <= t or w <= 0 or h <= 0 then
        return krol.capture(view.x + l * k, view.y + t * k, view.x + r * k, view.y + b * k, w, h)
    end
    local own = krol.capture(view.x + l * k, view.y + t * k, view.x + r * k, view.y + b * k, r - l, b - t)
    local sw, sh, bytes = krol.capture_bytes(own)
    if not sw or (sw == w and sh == h) then return own end
    krol.capture_drop(own)
    local scaled = krol.triangle_scaled(bytes, sw, sh, w, h)
    local name = krol.capture(0, 0, 1, 1)
    if scaled then krol.capture_put(name, w, h, scaled) end
    return name
end
function Save:Screenshot(area, width, height)
    local name
    if debug.getmetatable(area) ~= Rect and (krol.feature.screenshotNeedsRect or KrolBoot.forFramework) then
        if KrolBoot.forFramework then KrolBoot.typeError(2, 1, "Screenshot", KrolBoot.typeName("rect", "Rect"), area, area ~= nil) end
        error(string.format("bad argument #1 to 'Screenshot' (%s expected, got %s)", KrolBoot.typeName("rect", "Rect"),
                            area == nil and "no value" or (isValue(area) and "userdata" or type(area))), 2)
    end
    if KrolBoot.forFramework then
        local w = KrolBoot.luaInt(width, 2, "Screenshot", width ~= nil)
        local h = KrolBoot.luaInt(height, 3, "Screenshot", height ~= nil)
        name = KrolBoot.shotScaled(area.left, area.top, area.right, area.bottom, math.max(0, w), math.max(0, h))
        kept[name] = { krolScreenshot = true }
        return name
    end
    if isValue(area) then
        -- (At the part's own size in the drawer's figures, whatever it is enlarged to on the screen: the calligraphy
        -- sets a stroke's shot point by point against the stroke's picture, which is at the scene's size. That the
        -- original gives it so follows from its puzzle working.)
        local k = view.s
        name = krol.capture(view.x + area.left * k, view.y + area.top * k, view.x + area.right * k, view.y + area.bottom * k,
                            math.ceil(area.right - area.left), math.ceil(area.bottom - area.top))
    else
        name = krol.capture(0, 0, krol.screen_width or 800, krol.screen_height or 600)  -- (the whole screen)
    end
    kept[name] = { krolScreenshot = true }
    return name
end
function Save:GetScreenshotNames()
    local names = {}
    for name, v in pairs(kept) do
        if type(v) == "table" and v.krolScreenshot then names[#names + 1] = name end
    end
    table.sort(names)
    return names
end
if krol.feature.screenshotNamesAbsent then Save.GetScreenshotNames = nil end

