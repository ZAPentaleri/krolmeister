-- Part of the Krolmeister Project (2019-2026).
-- ── the game's own pointer ────────────────────────────────────────────────
-- The game's own pointer, drawn last if the platform wants it. Over the interface it is the panel's own shape, chosen
-- by the interface, which has one of two forms. Games 21, 22 and the second Dossier game: the panels are handlers asked
-- with the scene's records (see `KrolBoot.shapeAt`). Games 19 and 20 and the first Dossier game: the interface names
-- the panel's shape to the game as the pointer comes onto a panel, "" as it leaves them all, and the lit mark on each
-- move; the game shows that shape before any other (see `KrolBoot.namedPanelShape`). Games 26 to 32 by their own cursor
-- pass. A record that is done is not active, as the original answers (see "active" above): a place clicked, the item it
-- gave taken, no longer shows its shape.
-- Games 22 to 25 and 01R, and games 19, 20, 21 and D02 by the same steps: every handler is asked, the scene's records
-- and the interface's alike and wherever the pointer is, from the nearest to the farthest by depth (those of equal
-- depth the last made first); the first to answer gives the shape. A record answers only while active, not done and not
-- paused (itself or by its stream). A scripted record (`AR:Override`) answers with what its script's
-- `ChangeCursor(this, point, inViewport)` gives, if anything; a place answers with its `cursor` while the pointer is
-- over it (as its `mouseOver` says); the node answers with its turning pointers (see its turning in `krol_tick`); no
-- other record answers. A stream begun with `captureInput` answers too, behind its own records, naming no shape: so
-- nothing behind it is asked and the default shows. Nothing of the interface names a shape in this game. With nothing
-- answering, the default shape, not lit; but while a stream's next scene is still being made, the shape is left as it
-- was. Then, with an item in hand, the item's own pointer is shown in place of that shape (lit when the shape is a lit
-- one), unless the shape is one the game marks to show over an item (`overrideInv`: the arrows and the node's
-- pointers).
-- (The shape at a point of the scene, kept on KrolBoot so that a test can ask for it too.)
function KrolBoot.shapeAt(x, y)
    -- (Games 22 to 25 and 01R, as game 22's interface does: the panels answer before the scene. One answers when the
    -- pointer is in its rectangle and either it was not made with setCursor false or a control is under the pointer
    -- (see `KrolBoot.panelTaker`); it names the shape "MENU", or the one its picture message gave it, lit when over a
    -- control; and the scene is then not asked. Games 21 and the second Dossier game: the same panel answer with no
    -- setCursor test, a panel answering whenever the pointer is in it.)
    if krol.feature.panelAnswersShape then
        local sx, sy = krol.pointer()
        for i = #panels, 1, -1 do
            local p = panels[i]
            if p.visible and not KrolBoot.modernHides(p) then
                local px, py = panelPoint(p, sx, sy)
                local area = p.bg and (p.bg.at or p.bg.c.onScreen)
                if inRect(area, px, py) then
                    local over = KrolBoot.panelTaker(p, px, py) ~= nil
                    if not krol.feature.panelSetCursorTest or p.config.setCursor ~= false or over then
                        local shape = Cursor[p.pointerShape or "MENU"]
                        if over and type(shape) == "table" and shape.hot then shape = shape.hot end
                        return shape
                    end
                end
            end
        end
    end
    local list = {}
    -- (The nearest stream that captures the input: those behind it are not asked.)
    local from = 1
    for k = #streams, 2, -1 do
        local st = streams[k]
        if st.holdsMain and not st.ended and st.scene ~= "" and not st.paused then
            from = k
            break
        end
    end
    -- (Games 19 and 20: the highest layer taking the input, see `KrolBoot.captureFrom`. Game 19's records answer while
    -- active and not done, with no test of the record's pause.)
    local layerFrom = krol.feature.streamLayers and KrolBoot.captureFrom(false) or nil
    -- (Games 22 to 25 and 01R, game 21 and the second Dossier game: while the scene side is paused no record of it
    -- answers, the records' own test taking in the pause; a capturing stream still answers.)
    local sidePaused = KrolBoot.scenePaused == true and krol.feature.pausedSideGivesNoShape
    for k = (krol.feature.streamLayers and 1 or from), #streams do
        local st = streams[k]
        if KrolBoot.hears(k, layerFrom) and not (st.paused or st.held) and not sidePaused then
            for i = 1, #st.records do
                local u = st.records[i]
                local r = krol.backing(u)
                if r.krolActive and not r.done and (not r.paused or krol.feature.pointerShapeIgnoresPause) and (r.kind == "Override" or r.kind == "NavLogic") then
                    list[#list + 1] = { u = u, r = r, st = st, z = KrolBoot.ownDepth(r) + KrolBoot.streamShare(k),
                                        made = krol.feature.shapeTiesByMadeOrder and (r.madeOrder or 0) or k * 1e5 + i }
                end
            end
        end
    end
    -- (A capturing stream lies just behind its own records: games 22 to 25 and 01R, at its depth in the whole, 10k - 1;
    -- games 19 and 20, below the records of its layer.)
    if layerFrom ~= nil then list[#list + 1] = { capture = true, z = layerFrom - 5e5, made = -1 }
    elseif from > 1 and not krol.feature.streamLayers then
        if krol.feature.captureAtStreamDepth then list[#list + 1] = { capture = true, z = KrolBoot.streamShare(from) - 1, made = -1 }
        else list[#list + 1] = { capture = true, z = from * 1e6 - 5e5, made = from * 1e5 } end
    end
    table.sort(list, function(a, b)
        if a.z ~= b.z then return a.z > b.z end
        return a.made > b.made
    end)
    for _, e in ipairs(list) do
        local r = e.r
        if e.capture then
            return false
        elseif r.kind == "Override" then
            if type(r.ChangeCursor) == "function" then
                local was = sceneGlobals
                sceneGlobals = e.st.globals or was
                local ok, answer = pcall(r.ChangeCursor, e.u, Point:New(x, y), mouseIn)
                sceneGlobals = was
                if ok and type(answer) == "table" then return answer end
            end
        elseif r.mouseOver and type(r.cursor) == "table" and placed(r) then
            return r.cursor
        end
    end
    if nodeEdge and nodePointers[nodeEdge] and not sidePaused then return Cursor[nodePointers[nodeEdge]] end
    return nil
end
-- (For tests: the facing the main stream's node is shown at.)
function KrolBoot.mainFrame() return mainStream.frame or 0 end
-- (Which form of the interface chooses the pointer over a panel, in each game: the panel a handler answering with the
-- scene's records (21, 22, D02), or the interface naming the panel's shape to the game (19, 20, D01).)
-- (Games 19 and 20 and the first Dossier game: over a shown panel the pointer is the panel's own shape, "Menu" unless a
-- setImage to the panel named another, lit while a control proper is under the pointer: the interface's lit mark, sent
-- on each move with the first control in the panel's list that is under the pointer, shown, enabled and a control
-- proper, the text box typed into not put first. The game shows that shape before the item in hand and the scene's. Nil
-- when the pointer is on no shown panel.)
function KrolBoot.namedPanelShape(plain)
    local rx, ry = krol.pointer()
    local ix, iy = inView(uiView, rx, ry)
    for i = #panels, 1, -1 do
        local p = panels[i]
        if p.visible then
            local area = p.bg and (p.bg.at or p.bg.c.onScreen)
            if inRect(area, ix, iy) then
                local own = Cursor[p.pointerShape or "Menu"]
                local px, py = panelPoint(p, ix, iy)
                if KrolBoot.panelTaker(p, px, py, true) ~= nil and type(own) == "table" and type(own.hot) == "table" then own = own.hot end
                if type(own) == "table" and isValue(own.source) then return own end
                return plain
            end
        end
    end
    return nil
end
function KrolBoot.pointerShape(x, y)
    local plain = pointerDefault and Cursor[pointerDefault] or nil
    -- (Games 19 to 25, 01R and the second Dossier game: the pointer is chosen as games 22 to 25 and 01R's is, the
    -- panel's named shape first.)
    if krol.feature.pointerShapeByHandlers then
        if krol.feature.panelNamedShape then
            local own = KrolBoot.namedPanelShape(plain)
            if own ~= nil then return own end
        end
        -- (Game 20 while its root handler is paused: the scene's shape is left as it was, see `krol_tick`.)
        local shapeKept = krol.feature.rootPauseKeepsShape and KrolBoot.rootPaused == true and KrolBoot.lastShape ~= nil
        local shape = shapeKept and KrolBoot.lastShape or KrolBoot.shapeAt(x, y)
        if shape == nil then
            -- (Nothing answered: kept while a stream's next scene is being made, else the default.)
            local loading = nextScene ~= nil
            for k = 1, #streams do loading = loading or streams[k].pending ~= nil end
            shape = loading and KrolBoot.lastShape or plain
        elseif shape == false then
            shape = plain  -- (a capturing stream answered, naming none)
        end
        if type(shape) ~= "table" or not isValue(shape.source) then shape = plain end
        KrolBoot.lastShape = shape
        local held = Cursor.currentInv
        if held ~= nil and not (type(shape) == "table" and shape.overrideInv) then
            local item = itemPointers[Inventory[held.name]]
            if type(item) == "table" and isValue(item.regSrc) then
                local lit = type(shape) == "table" and shape.isHot
                return { source = lit and item.hotSrc or item.regSrc, point = lit and item.hotActivePt or item.regActivePt,
                         picture = itemPointers.ovl, name = held.name }
            end
        end
        return shape
    end
    -- (The first Dossier game: the panel's named shape, see `KrolBoot.namedPanelShape`.)
    if krol.feature.panelNamedShape then
        local own = KrolBoot.namedPanelShape(plain)
        if own ~= nil then return own end
    end
    local shape = nil
    -- (Games 26 to 32, as games 26 and 31 do it: the scene's cursor pass, see `KrolBoot.cursorPass`.)
    if KrolBoot.cursorPass then
        shape = KrolBoot.cursorPass(x, y)
    elseif not swallowed then
        -- (The first Dossier game: its streams all lie in one layer, so every one hears it; see
        -- `krol.feature.streamInputLayers`.)
        -- (The handlers are asked from the nearest, those equally near the last made first: a scripted record
        -- (`AR:Override`) answers with what its `ChangeCursor` gives, if anything; a place with its `cursor` while
        -- the pointer is on it. The first to answer gives the shape.)
        local layerFrom = krol.feature.streamLayers and KrolBoot.captureFrom(false) or nil
        local list = {}
        for k = 1, #streams do
            local st = streams[k]
            if KrolBoot.hears(k, layerFrom) and not (st.paused or st.held) then
                for i = 1, #st.records do
                    local u = st.records[i]
                    local r = krol.backing(u)
                    if r.krolActive and not r.done and ((r.kind == "Override" and type(r.ChangeCursor) == "function")
                                                       or (type(r.cursor) == "table" and placed(r))) then
                        list[#list + 1] = { u = u, r = r, st = st, z = KrolBoot.ownDepth(r) + KrolBoot.streamShare(k), made = k * 1e5 + i }
                    end
                end
            end
        end
        table.sort(list, function(a, b)
            if a.z ~= b.z then return a.z > b.z end
            return a.made > b.made
        end)
        for _, e in ipairs(list) do
            local r = e.r
            if r.kind == "Override" and type(r.ChangeCursor) == "function" then
                local was = KrolBoot.enterStreamScene and KrolBoot.enterStreamScene(e.st)
                local ok, answer = pcall(r.ChangeCursor, e.u, Point:New(x, y), mouseIn)
                if KrolBoot.leaveStreamScene then KrolBoot.leaveStreamScene(was) end
                if ok and type(answer) == "table" then
                    shape = answer
                    break
                end
            elseif type(r.cursor) == "table" then
                local px, py = x, y
                local m = r.transform
                if getmetatable(m) == Matrix and not (m.a == 1 and m.b == 0 and m.c == 0 and m.d == 1 and m.tx == 0 and m.ty == 0) then
                    local inv = m:Inverse()
                    px, py = x * inv.a + y * inv.c + inv.tx, x * inv.b + y * inv.d + inv.ty
                end
                if onPlace(r, px, py) then
                    shape = r.cursor
                    break
                end
            end
        end
    end
    local plain = pointerDefault and Cursor[pointerDefault] or nil
    if shape == nil and nodeEdge and nodePointers[nodeEdge] then shape = Cursor[nodePointers[nodeEdge]] end
    if shape == nil then shape = swallowed and plain and plain.hot or plain end
    if type(shape) ~= "table" or not isValue(shape.source) then shape = plain end
    return shape
end
-- (Game 19: as the pointer is drawn, after the interface, with no item in hand, every stream with a scene, in the
-- streams' order, has its scene's `Scene.RenderAttachment` called, when it has one, with the viewport's transform
-- followed by a move to the pointer on the screen; an error in it is only noted. The puzzles draw the piece in hand
-- there. Then the pointer itself.)
if krol.feature.renderAttachment then
    function KrolBoot.drawRenderAttachments(rx, ry)
        if rx >= 0 then KrolBoot.attachmentAt = { rx, ry } end
        local at = KrolBoot.attachmentAt
        if at == nil or KrolBoot.heldName ~= nil then return end
        local base = getmetatable(Viewport.transform) == Matrix and Viewport.transform or Matrix.identity
        local was = { Scene.time, Scene.name, Scene.streamName, Scene.elapsedTime, Scene.frame, sceneGlobals }
        for k = 1, #streams do
            local st = streams[k]
            local f = st.renderAttachment
            if type(f) == "function" and not st.ended and st.scene ~= nil and st.scene ~= "" then
                Scene.time, Scene.name, Scene.streamName, Scene.elapsedTime, Scene.frame = st.time, st.scene, st.name, st.elapsed or 0, st.frame or 0
                sceneGlobals = st.globals or was[6]
                local ok, why = pcall(f, base * Matrix:Translation(at[1], at[2]))
                if not ok then note("a scene's render attachment stopped: " .. tostring(why)) end
            end
        end
        Scene.time, Scene.name, Scene.streamName, Scene.elapsedTime, Scene.frame, sceneGlobals = was[1], was[2], was[3], was[4], was[5], was[6]
    end
end
local function pointerDraw(rx, ry, x, y)
    if KrolBoot.drawRenderAttachments then KrolBoot.drawRenderAttachments(rx, ry) end
    -- (In the modern view the platform draws the pointer in its own shapes, from the one the game would show,
    -- which is kept for it here.)
    if KrolBoot.modern then
        KrolBoot.shapeNow = KrolBoot.pointerShape(x, y)
        return
    end
    -- (Games 20 to 25, 01R and the second Dossier game: the handlers are asked for the shape every frame, whether or not the engine draws the
    -- pointer, as the original's window asks them: scripts keep what they learn there, such as the sound board's slider
    -- under the pointer, which it then takes on a press.)
    if krol.feature.pointerShapeAskedEveryFrame and not (krol.pointer_shown() and pointerPicture and rx >= 0) then
        KrolBoot.pointerShape(x, y)
        return
    end
    -- (A shape names its own picture where the start-up gives one per shape (games 26 to 32), else the start-up's one
    -- picture of all shapes is drawn from.)
    if not krol.pointer_shown() or rx < 0 then return end
    local shape = KrolBoot.pointerShape(x, y)
    local function drawShape(s)
        if type(s) ~= "table" or not isValue(s.source) then return end
        local picture = s.picture or pointerPicture
        if not picture then return end
        local sr, pt = s.source, s.point
        krol.image_draw(picture, sr.left, sr.top, sr.right, sr.bottom, rx - (pt and pt.x or 0), ry - (pt and pt.y or 0))
    end
    -- (Games 26 to 32: the item in hand's own shape first, the pointer's over it; see `KrolBoot.handPointer`.)
    if KrolBoot.handPointer then drawShape(KrolBoot.handPointer()) end
    drawShape(shape)
end

