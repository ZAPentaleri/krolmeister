-- Part of the Krolmeister Project (2019-2026).
-- ── pointer classes for the platform ──────────────────────────────────────
-- The platform's pointer class for one of the game's pointer shapes, and its way, in the vocabulary every engine
-- shares, by the shape's name as the package's table gives it (`krol.pointer_classes`, "class" or "class:way"; see
-- the packager's engines/ folder): a lit form takes its own name's entry ("...hot") if the table has one, else its plain
-- name's; a later game's lit name (ending "Hot") its plain name's; an entry ending "*" covers the names it begins. A
-- shape drawn with the "None" pointer's picture shows nothing, whatever its name. A name the table lacks: the
-- default pointer unlit is "look", any other "touch".
function KrolBoot.pointerClass(shape)
    if type(shape) ~= "table" then return "look", "" end
    local name = string.lower(tostring(shape.name or ""))
    if name == "" then return "look", "" end
    local none = rawget(Cursor, "None")
    if type(none) == "table" and isValue(none.source) and isValue(shape.source) and shape.source == none.source then return "none", "" end
    local classes = KrolBoot.pointerClasses
    if classes == nil then
        classes = {}
        for k, v in pairs(krol.pointer_classes or {}) do classes[string.lower(k)] = v end
        KrolBoot.pointerClasses = classes
    end
    local entry = shape.isHot and classes[name .. "hot"] or classes[name]
    if entry == nil and string.sub(name, -3) == "hot" then entry = classes[string.sub(name, 1, -4)] end
    if entry == nil then
        for k, v in pairs(classes) do
            if string.sub(k, -1) == "*" and string.sub(name, 1, #k - 1) == string.sub(k, 1, -2) then
                entry = v
                break
            end
        end
    end
    if entry == nil then
        if pointerDefault and shape == Cursor[pointerDefault] then return "look", "" end
        return "touch", ""
    end
    local class, way = string.match(entry, "^([^:]*):?(.*)$")
    return class, way
end

function krol_modern_facts()
    local screen = screenNow()
    local l, t, r, b = viewRect()
    local L, T, R, B = round(l), round(t), round(r), round(b)
    local s = sceneView.s
    local out = { '{"screen":', q(screen), string.format(',"view":[%d,%d,%d,%d]', L, T, R, B) }
    local bar = { '{"id":0,"off":' .. tostring(not KrolBoot.menuOpenable()) .. ',"news":false,"role":""}' }
    for _, e in ipairs((barButtons())) do
        bar[#bar + 1] = string.format('{"id":%d,"off":%s,"news":false,"role":%s}', e.id, tostring(not (e.w.enabled and e.p.enabled)),
                                      q(e.id >= 20 and e.what or ""))
    end
    out[#out + 1] = ',"bar":[' .. table.concat(bar, ",") .. "]"
    local items = {}
    for _, name in ipairs(KrolBoot.heldInOrder()) do items[#items + 1] = itemNumber(name) end
    out[#out + 1] = ',"items":[' .. table.concat(items, ",") .. "]"
    local held = Cursor.currentInv
    out[#out + 1] = ',"held":' .. (held and itemNumber(held.name) or -1)
    -- The words: in a conversation its own box's line, otherwise the caption box's.
    local text, mark, kind, from = "", nil, "spoken", widgets["cctext"]
    local convo = widgets["convodialog"]
    if convo and convo.panel.visible then kind, from = "conversation", widgets["convocctext"] end
    if from and not (kind == "conversation" and from.hidden) then text, mark = words(from.text, from.auto) end
    -- (Games 26 to 32: the frame's caption, a record of their interface; see KrolBoot.captionText.)
    if from == nil and KrolBoot.captionText then
        local caption = KrolBoot.captionText()
        if caption then text, mark = words(caption, false) end
    end
    out[#out + 1] = ',"text":' .. q(text) .. ',"kind":' .. q(kind) .. ',"ink":' .. (from and lineInk(from, mark) or '""')
    local said, inks = {}, {}
    for _, w in ipairs((replies())) do
        local line, m = words(w.text, w.auto)
        said[#said + 1] = q(line)
        inks[#inks + 1] = lineInk(w, m)
    end
    out[#out + 1] = ',"replies":[' .. table.concat(said, ",") .. '],"replyInks":[' .. table.concat(inks, ",") .. "]"
    out[#out + 1] = ',"question":-1,"puzzle":false,"frames":0'
    -- The places to touch, in the scene picture's measure as the platform shows it (the screen's, from the view's
    -- corner).
    local places = {}
    if screen == "game" then
        for _, c in ipairs(clickables()) do
            local pk, way = KrolBoot.pointerClass(c.r.cursor)
            if pk ~= "go" then way = "" end
            pk = pk == "go" and "go" or pk == "talk" and "person" or "thing"
            local x0, y0 = (c.x - c.wide / 2) * s, (c.y - c.tall / 2) * s
            places[#places + 1] = string.format('{"kind":"%s","way":"%s","area":[%d,%d,%d,%d]}', pk, way, round(x0), round(y0),
                                                round(x0 + c.wide * s), round(y0 + c.tall * s))
        end
    end
    out[#out + 1] = ',"places":[' .. table.concat(places, ",") .. "]"
    if screen == "menu" then
        local saves = {}
        for _, name in ipairs(KrolBoot.savedGames(true)) do saves[#saves + 1] = q(name) end
        out[#out + 1] = ',"menu":{"continue":true,"second":false,"more":false,"credits":false,"help":false,"unsaved":'
                        .. tostring(KrolBoot.playedSinceSave() == true) .. ',"saves":[' .. table.concat(saves, ",") .. "]}"
    end
    -- The money, where the package says the game keeps some (game 24's pennies): the amount in the game's table, the
    -- currency, the platform's number (30) for the game's own button for it, and whether the game shows it now
    -- (KrolBoot.moneyShown: as the game's own button or item for it shows).
    local money = krol.money
    if type(money) == "table" and type(VarTable) == "table" then
        local mw = money.button ~= "" and widgets[string.lower(money.button)] or nil
        local button = mw and mw.kind ~= "VarStatic" and 30 or -1
        out[#out + 1] = string.format(',"money":{"amount":%s,"currency":%s,"icon":%s,"button":%d,"shown":%s}',
                                      q(tostring(math.floor(tonumber(VarTable[money.var]) or 0))), q(money.currency), q(money.icon), button,
                                      tostring(KrolBoot.moneyShown()))
    end
    -- The interface's elements, in the vocabulary every engine shares (see KrolBoot.uiElements).
    local ui = {}
    for _, e in ipairs(KrolBoot.uiElements()) do
        ui[#ui + 1] = string.format('{"role":%s,"kind":%s,"action":%d,"shown":%s,"enabled":%s,"open":%s,"news":%s,"page":%s,"icon":%s,"value":%s,"currency":%s}',
                                    q(e.role), q(e.kind), tonumber(e.action) or -1, tostring(e.shown == true), tostring(e.enabled ~= false),
                                    tostring(e.open == true), tostring(e.news == true), q(e.page), q(e.icon), q(e.value), q(e.currency))
    end
    out[#out + 1] = ',"ui":[' .. table.concat(ui, ",") .. "]"
    -- The words up now, in the form every engine shares (see KrolBoot.captions).
    out[#out + 1] = ',"captions":[' .. table.concat(KrolBoot.captions(), ",") .. "]"
    -- The pointer, while it is shown (a mouse, or the steering pad): where it is in the scene picture and what over.
    if krol.pointer_shown() then
        local x, y = krol.pointer()
        local vx, vy = round(x - L), round(y - T)
        local shape, way, over = "arrow", "", false
        if screen == "game" and vx >= 0 and vy >= 0 and vx < R - L and vy < B - T then
            local now = KrolBoot.shapeNow
            -- (Lit: games 22 to 25 and 01R's lit form, or a later game's pointer named as lit, "...Hot".)
            over = type(now) == "table" and (now.isHot == true or string.lower(string.sub(tostring(now.name or ""), -3)) == "hot")
            if held then shape = "item" else shape, way = KrolBoot.pointerClass(now) end
        end
        out[#out + 1] = string.format(',"pointer":{"x":%d,"y":%d,"shape":"%s","way":"%s","over":%s,"item":%d}', vx, vy, shape, way,
                                      tostring(over), held and itemNumber(held.name) or -1)
    end
    -- (Every game on this engine has the platform's controls square, on plain black.)
    out[#out + 1] = ',"typing":' .. tostring(krol_typing() ~= nil) .. ',"space":false,"controls":"squareOnBlack"}'
    return table.concat(out)
end

