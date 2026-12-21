-- Part of the Krolmeister Project (2019-2026).
-- ── the inventory: items carried, one in hand ───────────────────────────────
function neo.give(item)
    if not R.D.items[item] then R.log("no item named " .. tostring(item)) end
    S.got[item] = true
    for _, have in ipairs(S.items) do
        if have == item then return end
    end
    S.items[#S.items + 1] = item
    R.log("item given: " .. tostring(item))
    if R.manifest.take_sound then neo.sound(R.manifest.take_sound) end
end
function neo.take(item)
    for i, have in ipairs(S.items) do
        if have == item then
            table.remove(S.items, i)
            if S.hand == item then S.hand = nil end
            R.log("item taken: " .. tostring(item))
            return true
        end
    end
    return false
end
function neo.has(item)
    for _, have in ipairs(S.items) do
        if have == item then return true end
    end
    return false
end
-- The item in hand now (nil for none); with a name, puts that one in hand (it must be carried); with false, none.
function neo.hand(item)
    if item == nil then return S.hand end
    if item == false then S.hand = nil elseif neo.has(item) then S.hand = item end
    return S.hand
end
function neo.items() return R.copy(S.items) end
function R.item_name(item)
    local def = R.D.items[item]
    return (def and def.name) or item
end

-- Clicking an item on the bar: takes it in hand, puts it back, or uses the item in hand on it. An item with
-- `activate(item)` runs that instead of being taken in hand (unless it gives false: then it is taken in hand).
function R.click_item(item)
    if S.hand == nil then
        local def = R.D.items[item]
        if def and def.activate and R.run(def.activate, item) ~= false then return end
        S.hand = item
        return
    end
    if S.hand == item then
        S.hand = nil
        return
    end
    local held, def, heldDef = S.hand, R.D.items[item], R.D.items[S.hand]
    if def and type(def.use) == "table" and def.use[held] then
        R.run(def.use[held], item, held)
    elseif heldDef and type(heldDef.use) == "table" and heldDef.use[item] then
        R.run(heldDef.use[item], held, item)
    else
        S.hand = item
    end
end

-- An item drawn in a square: its picture fitted (a sprite's at its `frame`, with its `warp`), else its sketch icon.
function R.draw_item(item, x, y, size)
    local def = R.D.items[item] or {}
    local pic = R.value(def.picture)
    if pic and not R.sketch_only() then
        local w, h = R.picture_size(pic)
        if w then
            local k = math.min(size / w, size / h, 1)
            local dw, dh = math.floor(w * k), math.floor(h * k)
            local o = {}
            for key, v in pairs(type(def.warp) == "table" and def.warp or {}) do o[key] = v end
            o.frame = def.frame
            if R.picture(pic, x + math.floor((size - dw) / 2), y + math.floor((size - dh) / 2), dw, dh, o) then return end
        end
    end
    R.sketch.icon(def.icon, x, y, size, def.color, def.name or item)
end

-- ── sounds and music ────────────────────────────────────────────────────────
-- Channels: 1 the voices, 2 the music, 3 to 9 the game's own by number, 10 to 17 the effects in turn.
R.next_effect = 10
function neo.sound(name, opts)
    opts = opts or {}
    local channel = opts.channel
    if not channel then
        channel = R.next_effect
        R.next_effect = R.next_effect + 1
        if R.next_effect > 17 then R.next_effect = 10 end
    end
    host.sound(channel, name, opts.loop and 0 or (opts.loops or 1), opts.volume or 100, opts.kind or "effects")
    return channel
end
function neo.music(name, opts)
    opts = opts or {}
    if R.music_now == name then return end
    R.music_now = name
    if not name then
        host.stop(2)
        return
    end
    host.sound(2, name, 0, opts.volume or 70, "music")
end
function neo.stop_sound(channel) host.stop(channel) end
function neo.playing(channel) return host.playing(channel) end
