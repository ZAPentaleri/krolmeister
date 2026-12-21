-- Part of the Krolmeister Project (2019-2026).
-- ── test aids ─────────────────────────────────────────────────────────────
-- A test aid: the flags named are set and the game's own stream is sent to a scene.
function krol_debug_scene(scene, flags)
    -- ("BEAM" among the flags is not a flag: it has every flashlight count as switched on.)
    for name in string.gmatch(flags or "", "[^,]+") do
        if name == "BEAM" then beamForced = true else Flags[name] = true end
    end
    jumpTo = tonumber(scene) or scene
end

function krol_debug_clickables()
    local out = {}
    for i, c in ipairs(clickables()) do
        if i > 14 then break end
        out[#out + 1] = string.format("[%d z%.0f %d,%d %dx%d %s%s]", c.stream, c.z % 1e6, c.x, c.y, c.wide, c.tall, tostring(c.r.kind) .. " " .. tostring(c.r.ovl or c.r.name or ""), type(c.r.cursor) == "table" and (" cur=" .. tostring(c.r.cursor.name)) or "")
    end
    for i = 1, #panels do
        local q = panels[i]
        if q.visible then
            for j = 1, #q.list do
                local w = q.list[j]
                if w.kind == "Button" and not w.hidden and w.enabled and q.enabled then
                    local o = widgetRect(w)
                    if o then out[#out + 1] = string.format("<%s %d,%d %dx%d>", tostring(w.c.name), (o.left + o.right) / 2, (o.top + o.bottom) / 2, o.right - o.left, o.bottom - o.top) end
                end
            end
        end
    end
    for k = 1, #streams do
        local st = streams[k]
        local active, handlers, kinds = 0, 0, {}
        for i = 1, #st.records do
            local r = krol.backing(st.records[i])
            if r.krolActive then
                active = active + 1
                kinds[r.kind or "?"] = (kinds[r.kind or "?"] or 0) + 1
                for key, v in pairs(r) do
                    if type(key) == "string" and string.sub(key, 1, 2) == "On" and type(v) == "function" then kinds[key] = (kinds[key] or 0) + 1 end
                end
            end
        end
        local parts = {}
        for name, n in pairs(kinds) do parts[#parts + 1] = name .. "=" .. n end
        table.sort(parts)
        out[#out + 1] = string.format("{%s %s%s%s records=%d active=%d %s}", tostring(st.name), tostring(st.scene), st.paused and " paused" or "", st.held and " held" or "", #st.records, active, table.concat(parts, ","))
    end
    return table.concat(out, " ")
end

-- (A test aid for a test driver: whether someone is still speaking, a talking sheet running or a voice
-- playing, in any stream; a conversation takes a reply only once its lines are over.)
function krol_debug_talking()
    for k = 1, #streams do
        for _, u in ipairs(streams[k].records) do
            local r = krol.backing(u)
            if r.kind == "Xsheet" and r.krolActive and r.sheet and not r.paused then return true end
            if r.kind == "Sound" and r.krolActive and r.kindBegun and not r.done and r.channel == SoundChannel.PlayerVoice then return true end
        end
    end
    return false
end

-- (A test aid for a test driver: one line for each place that takes a click, nearest first, "P x y w h kind
-- cursor scene name"; one for each enabled button of the interface, "B x y w h name"; one for each stream,
-- "S name scene [paused] [held]". Places are in the screen's figures.)
function krol_debug_places()
    local out = {}
    local function word(v)
        v = tostring(v == nil and "-" or v)
        v = v:gsub("%s", "_")
        return v == "" and "-" or v
    end
    for _, c in ipairs(clickables()) do
        local r = c.r
        local cur = type(r.cursor) == "table" and r.cursor.name or r.cursor
        -- (Put on the screen as the scene is: the scene's places are in its own figures.)
        out[#out + 1] = string.format("P %d %d %d %d %s %s %s %s", sceneView.x + c.x * sceneView.s, sceneView.y + c.y * sceneView.s,
                                      c.wide * sceneView.s, c.tall * sceneView.s, word(r.kind), word(cur),
                                      word(type(r.scene) ~= "function" and r.scene or "?"), word(r.messagingName or r.ovl or r.name))
    end
    for i = 1, #panels do
        local q = panels[i]
        if q.visible then
            for j = 1, #q.list do
                local w = q.list[j]
                -- (Buttons, and the other things of a panel that can be chosen: a conversation's replies among them.
                -- After the name, the kind and the words, if any.)
                if w.kind ~= "Static" and w.kind ~= "Bg" and not w.hidden and w.enabled and q.enabled then
                    local o = widgetRect(w)
                    if o then
                        local x, y = (o.left + o.right) / 2, (o.top + o.bottom) / 2
                        local v = panelView(q)
                        out[#out + 1] = string.format("B %d %d %d %d %s %s %s", v.x + x * v.s, v.y + y * v.s, (o.right - o.left) * v.s,
                                                      (o.bottom - o.top) * v.s, word(w.c.name), word(w.kind), word(w.text))
                    end
                end
            end
        end
    end
    for k = 1, #streams do
        local st = streams[k]
        out[#out + 1] = string.format("S %s %s %d%s%s", word(st.name), word(st.scene), st.frame or 0, st.paused and " paused" or "", st.held and " held" or "")
    end
    -- (Parted by the unit separator, not a new line: the driver's answers are a line each.)
    return table.concat(out, "\31")
end

-- (A test aid: the buttons of the strips along the screen's foot (the panels whose background is named "LowerMatte"
-- and more), each "NAME PICTURE L T R B" with its resting picture as the interface finds it, one a line.)
function krol_debug_bar()
    local out = {}
    for _, p in ipairs(panels) do
        local bg = p.bg and tostring(p.bg.c.name) or ""
        local strip = string.sub(bg, 1, 10) == "LowerMatte"
        for _, w in ipairs(p.list) do
            -- (And any other panel's buttons that show a panel: game 24's pennies are one.)
            if strip or string.sub(tostring(w.c.name or ""), 1, 4) == "Show" then
                local o = w.kind == "Button" and w.c.overlay
                if type(o) == "table" and o.ovl and isValue(o.source) then
                    out[#out + 1] = string.format("%s pui_default:%s %d %d %d %d", tostring(w.c.name), o.ovl, o.source.left, o.source.top,
                                                  o.source.right, o.source.bottom)
                end
                -- (Its picture drawn over that, where it has one, named with "+fg".)
                local f = w.kind == "Button" and w.c.foregroundOverlay
                if type(f) == "table" and f.ovl and isValue(f.source) then
                    out[#out + 1] = string.format("%s+fg pui_default:%s %d %d %d %d", tostring(w.c.name), f.ovl, f.source.left, f.source.top,
                                                  f.source.right, f.source.bottom)
                end
            end
        end
    end
    return table.concat(out, "\31")
end

-- (A test aid: each panel, by its background's name, with the stream whose scene made it, "-" for none that ends.)
function krol_debug_panels()
    local out = {}
    for _, p in ipairs(panels) do
        local who = p.owner and "gone" or "-"
        for k = 1, #streams do
            if streams[k].records == p.owner then who = streams[k].name .. ":" .. tostring(streams[k].scene) end
        end
        local bg = p.list[1] and p.list[1].c.name
        out[#out + 1] = tostring(bg) .. "=" .. who
    end
    return table.concat(out, " ")
end

-- (A test aid: the items held, and the buttons of the panel that took them, with their state.)
function krol_debug_items()
    local out = {}
    for name in pairs(held) do out[#out + 1] = "held:" .. name end
    if itemsIn then
        for _, w in ipairs(itemsIn.list) do
            if w.item then
                local pl = w.place or w.at
                out[#out + 1] = string.format("button:%s:%s:hidden=%s:place=%s", tostring(w.c.name), tostring(w.item), tostring(w.hidden),
                    pl and string.format("%d,%d,%d,%d", pl.left, pl.top, pl.right, pl.bottom) or "none")
            end
        end
        out[#out + 1] = "panel visible=" .. tostring(itemsIn.visible) .. " bg=" .. tostring(itemsIn.bg and itemsIn.bg.c.name) .. " scroll=" .. tostring(itemsIn.scroll or itemsIn.first)
    else
        out[#out + 1] = "no panel has taken items"
    end
    return table.concat(out, " ")
end
