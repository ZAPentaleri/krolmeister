-- Part of the Krolmeister Project (2019-2026).
-- ── drawing the interface ─────────────────────────────────────────────────
local function interfaceDrawAll(sx, sy, down)
    for i = 1, #panels do
        local p = panels[i]
        if p.visible and not KrolBoot.modernHides(p) then
            -- (A panel of the scene's is drawn through the scene's view, its pointer in its figures; see sceneOwned.)
            local x, y = panelPoint(p, sx, sy)
            useView(panelView(p))
            local within = p.scrolls and p.bg and (p.bg.at or p.bg.c.onScreen) or nil
            -- A panel may have a color of its own, laid over the screen under its things: the game's "modal"
            -- panel is a see-through black over the whole screen, shown behind a menu or dialog to dim the game.
            -- (The original shows it behind the cheat dialog.)
            local tint, area = p.config and p.config.color, p.bg and (p.bg.at or p.bg.c.onScreen)
            if isValue(tint) and (tint.a or 0) > 0 and area then
                krol.clip()
                krol.fill(area.left, area.top, area.right, area.bottom, tint.r or 0, tint.g or 0, tint.b or 0, tint.a)
            end
            -- (The text box being typed into is drawn last, over the panel's other things: in the cheat dialog the
            -- search box is dark while it is typed into and pale, under the see-through plate laid after it, when it is
            -- not. Games 19 to 22 and the Dossier games draw the focused control last, of whatever kind.)
            local typing = (krol.feature.focusedDrawnLast and KrolBoot.focusPressed) or (cheat.typingBox and cheat.typingBox()) or nil
            local order = {}
            for j = 1, #p.list do
                if p.list[j] ~= typing then order[#order + 1] = p.list[j] end
            end
            if typing and typing.panel == p then order[#order + 1] = typing end
            for j = 1, #order do
                local w = order[j]
                local o = widgetRect(w)
                -- (Game 22: a scrolling panel clips nothing. A thing of it is drawn only while its place, moved by the
                -- scroll, meets the panel's window, the background too; then its pictures only when wholly within the
                -- window, its words whole. Games 23, 24, 25 and 01R: every panel, scrolling or not, draws each thing
                -- through its own rectangle, nothing clipped (see `KrolBoot.panelClip`); a scrolled panel's background,
                -- moved with the rest, is then not drawn.)
                local drawsWhole = krol.feature.scrollPanelDrawsWhole and within and p.scrolls and (laidOut(w) or w.kind == "Bg")
                local outsideWindow = false
                KrolBoot.wholeIn = nil
                local panelRect = krol.feature.panelThingsOwnRect and p.bg and (p.bg.at or p.bg.c.onScreen) or nil
                KrolBoot.panelClip = panelRect and { rect = panelRect, stopped = false } or nil
                if panelRect then
                    KrolBoot.wholeIn = panelRect
                    krol.clip()
                elseif drawsWhole then
                    local r = o
                    if o and w.kind == "Bg" then r = Rect:New(o.left, o.top - (p.scrolled or 0), o.right, o.bottom - (p.scrolled or 0)) end
                    outsideWindow = not (r and r.left < within.right and within.left < r.right and r.top < within.bottom and within.top < r.bottom)
                    KrolBoot.wholeIn = within
                    krol.clip()
                elseif within and p.scrolls and laidOut(w) then krol.clip(within.left, within.top, within.right, within.bottom) else krol.clip() end
                if w.kind == "Button" and o then KrolBoot.buttonFade(w, p, o, x, y, down) end
                KrolBoot.controlFade(w, p, o, x, y, down)
                local fades = krol.feature.controlsFade and w.partFades or nil
                -- (Games 19 to 22 and the Dossier games: a control hidden by its script is drawn on while it fades
                -- out; see `KrolBoot.hiddenFading`.)
                local fadingOut = KrolBoot.hiddenFading(w)
                if (not w.hidden or fadingOut) and o and not outsideWindow then
                    local c = w.c
                    if w.kind == "Button" then
                        local state = "normal"
                        if not (w.enabled and p.enabled) then state = "disabled"
                        elseif inRect(o, x, y) then state = down and "pressed" or "over" end
                        local states = c.renderStates
                        local tint = nil
                        if type(states) == "table" then
                            tint = states[state]
                            if tint == nil and state == "pressed" then tint = states.over end
                            if tint == nil then tint = states.normal end
                        end
                        -- (Games 22 to 25, 01R and D01: each picture in the color it has faded to; see
                        -- `KrolBoot.buttonFade`.)
                        if w.fadeNow then tint = w.fadeNow end
                        picture(w.overlay, o, isValue(tint) and tint or nil)
                        -- (What lies on a button that cannot be used is drawn grayed, half as bright and a little
                        -- see-through: the color the original's interface gives a disabled thing's picture when its
                        -- script gives none. So the original's action bar shows its items dim until the bar can be
                        -- used.)
                        if w.fadeNow then
                            picture(w.foreground or c.foregroundOverlay, o, w.fadeFgNow)
                        else
                            picture(w.foreground or c.foregroundOverlay, o, state == "disabled" and Color:New(200, 128, 128, 128) or nil)
                        end
                    elseif w.kind == "Slider" then
                        -- Its track, the filled part up to its figure, and its handle there.
                        -- (Games 19 to 22 and the Dossier games: each picture in the color it has faded to; see
                        -- `KrolBoot.controlFade`.)
                        picture(w.overlay, o, fades and fades.track or nil)
                        local low, high = tonumber(c.min) or 0, tonumber(c.max) or 100
                        local share = math.max(0, math.min(1, ((tonumber(w.value) or low) - low) / math.max(high - low, 1)))
                        local at = o.left + (o.right - o.left) * share
                        local hs = type(c.handleOverlay) == "table" and isValue(c.handleOverlay.source) and c.handleOverlay.source or nil
                        if fades and hs then
                            -- (Games 19 to 22 and the Dossier games: the handle is its picture's width and the place's
                            -- height, its left the place's less half its width (rounded down) and on by the value's
                            -- share of the place's width, cut to a whole pixel toward the place's left; the fill, when
                            -- given, takes from its picture's left as many pixels as lie from the place's left to the
                            -- handle's, drawn from the place's left to the handle's, the place's height (stretched to
                            -- it). Where the handle's left lies before the place's, both rectangles handed to the D3DX
                            -- sprite run backward by as much, and the sprite (d3dx9_33) neither refuses nor turns them:
                            -- its quad runs from the place's left back to the handle's, its texture from the source's
                            -- left back by as much, with no culling and the texture's edge clamped; so the pixels left
                            -- of the fill's source are drawn left of the place, under the handle. At the place's left
                            -- exactly the widths are 0 and their scale 0 / 0: nothing.)
                            local hw = hs.right - hs.left
                            local v = math.max(low, math.min(high, tonumber(w.value) or low))
                            local step = high > low and math.floor((v - low) * (o.right - o.left) / (high - low)) or 0
                            local left = o.left - math.floor(hw / 2) + step
                            if type(c.fillOverlay) == "table" and isValue(c.fillOverlay.source) and left > o.left then
                                local fs = c.fillOverlay.source
                                picture({ ovl = c.fillOverlay.ovl, source = Rect:New(fs.left, fs.top, fs.left + left - o.left, fs.bottom) },
                                        Rect:New(o.left, o.top, left, o.bottom), fades.fill)
                            elseif type(c.fillOverlay) == "table" and isValue(c.fillOverlay.source) and left < o.left then
                                local fs = c.fillOverlay.source
                                local from = fs.left + left - o.left
                                local inside = math.max(from, 0)
                                if inside < fs.left then
                                    picture({ ovl = c.fillOverlay.ovl, source = Rect:New(inside, fs.top, fs.left, fs.bottom) },
                                            Rect:New(o.left - (fs.left - inside), o.top, o.left, o.bottom), fades.fill)
                                end
                                if from < 0 then
                                    -- (Beyond the picture's left edge the clamped texture repeats its first column.)
                                    picture({ ovl = c.fillOverlay.ovl, source = Rect:New(0, fs.top, 1, fs.bottom) },
                                            Rect:New(left, o.top, left - from, o.bottom), fades.fill)
                                end
                            end
                            picture(c.handleOverlay, Rect:New(left, o.top, left + hw, o.bottom), fades.handle)
                        elseif type(c.fillOverlay) == "table" and isValue(c.fillOverlay.source) then
                            local fs = c.fillOverlay.source
                            local shown = math.floor((fs.right - fs.left) * share)
                            if shown > 0 and fades then
                                picture({ ovl = c.fillOverlay.ovl, source = Rect:New(fs.left, fs.top, fs.left + shown, fs.bottom) },
                                        Rect:New(o.left, o.top, o.left + shown, o.top + fs.bottom - fs.top), fades.fill)
                            elseif shown > 0 then
                                krol.image_draw("pui_default:" .. c.fillOverlay.ovl, fs.left, fs.top, fs.left + shown, fs.bottom, o.left, o.top)
                            end
                        end
                        if hs and not fades then
                            local hw, hh = hs.right - hs.left, hs.bottom - hs.top
                            local left, top = math.floor(at - hw / 2), math.floor((o.top + o.bottom - hh) / 2)
                            picture(c.handleOverlay, Rect:New(left, top, left + hw, top + hh), fades and fades.handle or nil)
                        end
                    elseif w.kind == "ScrollBar" then
                        -- Nothing of it shows while there is nothing to scroll.
                        local parts = barParts(w)
                        if parts and krol.feature.scrollBarAsListBar then
                            -- (Games 22 to 25 and 01R and games 20, 21 and D02: drawn as the list box's bar is: its
                            -- track in its own picture, the arrows, and the handle in one piece; with nothing to scroll
                            -- no handle and the disabled colors. Games 23, 24, 25 and 01R: with nothing to scroll the
                            -- handle's rectangle is emptied and the rest drawn in the bar's own state, not disabled;
                            -- and every part takes the whole bar's state, lit while the pointer is over the bar.)
                            local whole = krol.feature.scrollBarWholeState and widgetRect(w) or nil
                            -- (Games 20, 21, 22 and D02: every part in the color it has faded to, the whole bar's
                            -- state; see `KrolBoot.controlFade`.)
                            local function part(of, at, key)
                                if type(of) ~= "table" or at == nil then return end
                                local states = type(of.renderStates) == "table" and of.renderStates or {}
                                local tint = parts.idle and not krol.feature.scrollBarWholeState and states.disabled or (inRect(whole or at, x, y) and (states.mouseOver or states.over) or states.normal)
                                if fades then tint = fades[key] end
                                picture(of.overlay, at, (fades or isValue(tint)) and tint or nil)
                            end
                            part(c, Rect:New(parts.up.left, parts.up.bottom, parts.up.right, parts.down.top), "track")
                            part(c.upArrow, parts.up, "up")
                            part(c.downArrow, parts.down, "down")
                            if not parts.idle then part(c.handle, parts.handle, "handle") end
                        elseif parts then
                            -- (Games 19 and D01: the arrows and handle in the color they have faded to, the whole
                            -- bar's state, the track too; see `KrolBoot.controlFade`.)
                            if fades and type(c.overlay) == "table" then
                                picture(c.overlay, Rect:New(parts.up.left, parts.up.bottom, parts.up.right, parts.down.top), fades.track)
                            end
                            local function arrow(part, at, key)
                                if type(part) ~= "table" then return end
                                local states = type(part.renderStates) == "table" and part.renderStates or {}
                                local tint = inRect(at, x, y) and (states.mouseOver or states.over) or states.normal
                                if fades then tint = fades[key] end
                                picture(part.overlay, at, (fades or isValue(tint)) and tint or nil)
                            end
                            arrow(c.upArrow, parts.up, "up")
                            arrow(c.downArrow, parts.down, "down")
                            if type(c.handle) == "table" then
                                -- (The handle's picture is drawn to the handle's length: its ends first, the middle
                                -- stretched.)
                                local hs = c.handle.overlay and c.handle.overlay.source
                                local h = parts.handle
                                if isValue(hs) and h.bottom - h.top >= 8 then
                                    local cap = math.min(4, math.floor((hs.bottom - hs.top) / 3))
                                    local ovl, tint = c.handle.overlay.ovl, fades and fades.handle or nil
                                    picture({ ovl = ovl, source = Rect:New(hs.left, hs.top, hs.right, hs.top + cap) }, Rect:New(h.left, h.top, h.right, h.top + cap), tint)
                                    picture({ ovl = ovl, source = Rect:New(hs.left, hs.top + cap, hs.right, hs.bottom - cap) }, Rect:New(h.left, h.top + cap, h.right, h.bottom - cap), tint)
                                    picture({ ovl = ovl, source = Rect:New(hs.left, hs.bottom - cap, hs.right, hs.bottom) }, Rect:New(h.left, h.bottom - cap, h.right, h.bottom), tint)
                                end
                            end
                        end
                    elseif w.kind == "ListBox" then
                        cheat.listDraw(w, o, x, y)
                    elseif w.kind == "RadioButton" or w.kind == "CheckBox" then
                        -- Its mark shows whole when it is chosen; otherwise its picture is tinted for the pointer's
                        -- being over it, as a button's is (and is not seen at all when the pointer is elsewhere).
                        local on = w.value and w.value ~= 0
                        -- (A checkbox's picture is drawn at its own size, at the left of its place and half way down
                        -- it, not stretched to the place. A button of a set is drawn so too: games 19 to 25, 01R and
                        -- the Dossier games draw and lay it out by the checkbox's own code.)
                        local function boxAt(overlay)
                            local src = type(overlay) == "table" and overlay.source
                            if not (isValue(src) and src.right > src.left) then return o end
                            local wide, tall = src.right - src.left, src.bottom - src.top
                            local read = krol.feature.checkMarkByFontHeight
                            -- (Those interfaces halve the room left toward zero.)
                            local room = o.bottom - o.top - tall
                            local top = o.top + ((read and room < 0) and -math.floor(-room / 2) or math.floor(room / 2))
                            -- (Games 19 to 25, 01R and the Dossier games (checkMarkByFontHeight):
                            -- with a font of some height, the mark lies a quarter of that height below the place's top
                            -- instead.)
                            if read then
                                local f = type(c.font) == "table" and interfaceFace(c.font) or nil
                                local fh = f and math.floor(KrolBoot.fontSize(f, 0)) or 0
                                if fh ~= 0 then top = o.top + math.floor(0.25 * fh) end
                            end
                            return Rect:New(o.left, top, o.left + wide, top + tall)
                        end
                        if fades then
                            -- (Games 19 to 22 and the Dossier games: the box in the color it has faded to, then the
                            -- mark in the same box in its own, which fades out once not chosen; see
                            -- `KrolBoot.controlFade`.)
                            local mark = c.radioOverlay or c.checkOverlay or w.overlay
                            local box = (type(w.overlay) == "table" and isValue(w.overlay.source)) and boxAt(w.overlay) or boxAt(mark)
                            picture(w.overlay, box, fades.box)
                            if mark ~= w.overlay then picture(mark, box, fades.mark) end
                        elseif on then
                            local mark = c.radioOverlay or c.checkOverlay or w.overlay
                            picture(mark, boxAt(mark), nil)
                        else
                            local states = type(c.renderStates) == "table" and c.renderStates or {}
                            local tint = inRect(o, x, y) and (down and states.pressed or states.mouseOver or states.over) or states.normal
                            picture(w.overlay, boxAt(w.overlay), isValue(tint) and tint or nil)
                        end
                    elseif w.kind == "Bg" and w.panel.scrolls and krol.feature.scrollPanelBgControl then
                        -- (Games 22 to 25 and 01R, as game 22's interface does, and games 19, 20 and 21 and the Dossier
                        -- games: a scrolling panel's background is a control like the others, drawn moved by the scroll
                        -- and within the panel's window.)
                        local dy = w.panel.scrolled or 0
                        if within and not KrolBoot.wholeIn then krol.clip(within.left, within.top, within.right, within.bottom) end
                        picture(w.overlay, Rect:New(o.left, o.top - dy, o.right, o.bottom - dy), nil)
                    elseif w.kind == "EditBox" and krol.feature.controlsFade then
                        -- (Games 19 to 22 and the Dossier games: while shown, the text box's picture closes 1 - 0.7^(30
                        -- x the frame's seconds) of the way toward its normal color whatever its state, from clear at
                        -- first; see `KrolBoot.partFade`.)
                        picture(w.overlay, o, KrolBoot.partFade(w, "box", c, "normal", 0.7))
                    else
                        picture(w.overlay, o, nil)
                    end
                    local text = w.text
                    -- (Games 19 to 25, 01R and both Dossier games' read-out shows the text its value was written into: see
                    -- `KrolBoot.varStaticText`.)
                    if w.kind == "VarStatic" and w.value ~= nil and not krol.feature.readOutShowsWritten then text = w.value end
                    -- (The interface's edit box; see `KrolBoot.editDraw`.)
                    local editDrawn = w.kind == "EditBox" and krol.feature.interfaceEditBox
                    if editDrawn then KrolBoot.editDraw(w, c, o, w == typing) end
                    -- (Only the text box being typed into shows the typing mark.)
                    if w.kind == "EditBox" and w == typing and not editDrawn then
                        text = tostring(text or "") .. ((math.floor(os.clock() * 2) % 2 == 0) and "|" or "")
                    end
                    local shownText, mark = words(text, w.auto)
                    if editDrawn then shownText = nil end
                    -- (A text box's chosen text is laid on the script's color for that and lettered in its other.)
                    local chosenBox = w.kind == "EditBox" and w.allChosen and tostring(w.text or "") ~= ""
                    if chosenBox then shownText = words(w.text, w.auto) end
                    if shownText and shownText ~= "" then
                        local how = type(c.font) == "table" and c.font or {}
                        local color = type(c.fontStates) == "table" and c.fontStates.normal or nil
                        if chosenBox then
                            local f = interfaceFace(how) or {}
                            local tall, wide = krol.text_measure(shownText, faceKind(f, false), KrolBoot.fontSize(f), 4000, false)
                            local back = c.selectedTextBackColor
                            if isValue(back) then
                                local mid = (o.top + o.bottom) / 2
                                krol.fill(o.left, math.floor(mid - tall / 2), math.min(o.right, o.left + math.ceil(wide or 0)), math.ceil(mid + tall / 2),
                                          back.r or 255, back.g or 255, back.b or 255, back.a or 255)
                            end
                            if isValue(c.selectedTextColor) then color = c.selectedTextColor end
                        end
                        -- (A thing that is disabled is lettered in the color its script gives for that: the
                        -- players' panel marks the row of the player now playing so.)
                        if not w.enabled and type(c.fontStates) == "table" and isValue(c.fontStates.disabled) then color = c.fontStates.disabled end
                        if not isValue(color) then color = colors[mark or 0] and colors[mark or 0].normal end
                        -- (Games 20 to 25, 01R and the second Dossier game: a color mark in the words wins over the thing's own color. The
                        -- caption box's script gives it black, and a caption marked <c0> is lettered in that mark's
                        -- light blue.)
                        if krol.feature.colorMarkWins and mark and colors[mark] and isValue(colors[mark].normal) then color = colors[mark].normal end
                        local at = o
                        -- (The words of a checkbox or a button of a set begin after its mark: game 23's options.)
                        local markSrc = (w.kind == "RadioButton" or w.kind == "CheckBox") and type(w.overlay) == "table" and w.overlay.source
                        -- (Games 22 to 25 and 01R, as game 22's interface does: always a mark's width and a quarter
                        -- after the place's left. Games 19, 20 and 21 and the two Dossier games the same. The plain gap
                        -- below is reached by no game.)
                        if krol.feature.checkWordsAfterMark and isValue(markSrc) then
                            at = Rect:New(o.left + math.floor(1.25 * (markSrc.right - markSrc.left)), o.top, o.right, o.bottom)
                        elseif isValue(markSrc) and markSrc.right - markSrc.left < o.right - o.left then
                            at = Rect:New(o.left + (markSrc.right - markSrc.left) + 4, o.top, o.right, o.bottom)
                        end
                        if w.kind == "EditBox" then
                            -- (No more of a text box's words show than fit it; when they are wider, their end
                            -- shows, where the typing is. Every engine with panels draws the interface's edit box
                            -- instead (`KrolBoot.editDraw`); this is reached only when its chosen-all words show.)
                            local f = interfaceFace(how) or {}
                            local _, wide = krol.text_measure(shownText, faceKind(f, false), KrolBoot.fontSize(f), 4000, false)
                            krol.clip(o.left, o.top, o.right, o.bottom)
                            if (wide or 0) > o.right - o.left then at = Rect:New(o.right - math.ceil(wide), o.top, o.right, o.bottom) end
                        end
                        if krol.feature.markedTextDrawing and not chosenBox and w.kind ~= "EditBox" then
                            KrolBoot.markedTextDraw(w, c, text, how, at, x, y)
                        else
                            textIn(shownText, interfaceFace(how), false, KrolBoot.hideTint(w, color), at, interfaceLay(how, w.kind), 255)
                        end
                    end
                end
            end
            KrolBoot.wholeIn = nil
            KrolBoot.panelClip = nil
            -- (The panel's tooltip over its things: see `KrolBoot.tooltipDraw`.)
            KrolBoot.tooltipDraw(p, x, y)
            useView(uiView)
        end
    end
end

