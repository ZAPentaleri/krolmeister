-- Part of the Krolmeister Project (2019-2026).
-- ── the overlay combiner (games 29 to 32) ────────────────────────────────────────────────────────────────────
-- `AR:OverlayCombiner{ rgbSource, alphaSource, onScreen (rectangles), rgbOvl, alphaOvl (pictures), [rgbTree, alphaTree,
-- invertAlpha, modColor] }` (the first five required, each an error of the original's). Its picture, made when first
-- drawn and again after any setting of rgbSource, alphaSource, rgbOvl, alphaOvl, rgbTree, alphaTree or invertAlpha,
-- whatever the value: rgbSource's part of rgbOvl, each point's alpha that alpha times the alpha of alphaSource's part
-- of alphaOvl at the same place (255 less it with invertAlpha) over 256; sources of different sizes are the original's
-- error line and give none. Drawn while visible at onScreen through the record's transform, in modColor (its alpha
-- always whole) with the record's alpha; a picture not onScreen's size is the error line and not drawn (each line ends
-- the original at the next frame). (The trees name the archive each picture is in: Krolmeister finds a picture by its
-- name alone.)
if krol.feature.overlayCombiner then
    local combinerNeeds = { "rgbSource", "alphaSource", "onScreen", "rgbOvl", "alphaOvl" }
    function AR:OverlayCombiner(t)
        if type(t) ~= "table" then programError("ar-fields", "table_expected", 3) end
        for _, k in ipairs(combinerNeeds) do
            if t[k] == nil then programError("combiner", "no_" .. fixedName(k):sub(5), 3) end
        end
        local u = inner.make("OverlayCombiner", t)
        local r = krol.backing(u)
        if r.rgbTree == nil then r.rgbTree = "" end
        if r.alphaTree == nil then r.alphaTree = "" end
        if r.invertAlpha == nil then r.invertAlpha = false end
        if r.modColor == nil then r.modColor = Color:New(255, 255, 255, 255) end
        r.krolRecombine = true
        return u
    end
    local function size(rect) return rect.right - rect.left, rect.bottom - rect.top end
    -- (A rectangle as the original writes one into its log lines: left, top, right, bottom, then width by height, by
    -- its own form from the package (game 32's spelled with %i, which Lua's format takes as %d).)
    function KrolBoot.rectText(rect)
        if type(rect) ~= "userdata" then return tostring(rect) end
        local w, h = size(rect)
        return string.format(word("combiner", "rect_text", "%d %d %d %d, %d by %d"), rect.left, rect.top, rect.right, rect.bottom, w, h)
    end
    inner.draw.OverlayCombiner = function(r, u)
        local rs, as, o = r.rgbSource, r.alphaSource, r.onScreen
        if type(rs) ~= "userdata" or type(as) ~= "userdata" or type(o) ~= "userdata" then return end
        if r.krolRecombine then
            r.krolRecombine, r.krolSizeLogged = nil, nil
            if r.krolCombined then krol.capture_drop(r.krolCombined) end
            r.krolCombined = nil
            local rw, rh = size(rs)
            local aw, ah = size(as)
            if rw ~= aw or rh ~= ah then
                -- (The original's error line: the original ends at the next frame.)
                errorLine(word("combiner", "sources_size_where", ""), string.format(word("combiner", "sources_size", "the sources differ in size: %s, %s and %s, %s"),
                                            tostring(r.rgbOvl), KrolBoot.rectText(rs), tostring(r.alphaOvl), KrolBoot.rectText(as)))
            else
                local rgbName = KrolBoot.treePicture(r.rgbTree, tostring(r.rgbOvl))
                local alphaName = KrolBoot.treePicture(r.alphaTree, tostring(r.alphaOvl))
                r.krolCombined = krol.image_combine(rgbName, rs.left, rs.top, rs.right, rs.bottom,
                                                      alphaName, as.left, as.top, as.right, as.bottom, r.invertAlpha == true)
                -- (A picture not found in its tree: the original's end with no message.)
                if r.krolCombined == nil and rw > 0 and rh > 0 then
                    local rgbMissing = not krol.has(rgbName)
                    KrolBoot.pictureMissing(rgbMissing and tostring(r.rgbOvl) or tostring(r.alphaOvl),
                                              rgbMissing and r.rgbTree or r.alphaTree)
                    return
                end
            end
        end
        if r.krolCombined == nil then return end
        local cw, ch = size(rs)
        local ow, oh = size(o)
        if cw ~= ow or ch ~= oh then
            if not r.krolSizeLogged then
                r.krolSizeLogged = true
                errorLine(word("combiner", "dest_size_where", ""), string.format(word("combiner", "dest_size", "the picture and its place differ in size: %s, %s"), tostring(rs), tostring(o)))
            end
            return
        end
        local m = isMatrix(r.transform) and r.transform or Matrix.identity
        local c = type(r.modColor) == "userdata" and r.modColor or Color:New(255, 255, 255, 255)
        krol.image_draw_moved(r.krolCombined, 0, 0, cw, ch, o.left, o.top, o.right, o.bottom, m.a, m.b, m.c, m.d, m.tx, m.ty,
                              alphaOf(r, 255), c.r or 255, c.g or 255, c.b or 255)
    end
end

