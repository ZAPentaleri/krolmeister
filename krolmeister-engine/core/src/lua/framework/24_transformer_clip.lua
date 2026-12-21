-- Part of the Krolmeister Project (2019-2026).
-- ── a transformer's clip (games 26 and 32) ──────────────────────────────────────────────────────────────────
-- A Transformer's `clip`, a rectangle in its own space (empty when not given), when not empty: its children are drawn
-- only inside it, as the rectangle lies carried by the transformer's own transform (the original draws the rectangle's
-- quad into the stencil before its children and takes it out after, so clips within clips meet; a pixel is inside when
-- its whole-number point is, left and top in, right and bottom out); and the pointer reaches them only while it is
-- inside it, carried back by the transformer's inverse transform (the same edges): the move pass tests it and goes on
-- only inside, the focused, cursor, button-down and wheel passes go on only while the last move tested inside (it is
-- inside at the making), the button-up passes always. (The drawing here holds to the upright rectangle round the
-- clip's four corners, which is the original's quad itself while the transform turns it by no angle or by quarter
-- turns; no script of games 26 to 32 turns a clipping transformer or one above it.) Game 32's conversation box holds
-- its line and replies so (Convo_SC).
local function clipOf(r)
    local c = r.kind == "Transformer" and r.clip or nil
    if type(c) ~= "userdata" or c.right == c.left and c.bottom == c.top then return nil end
    return c
end
-- (The clipping transformers a record hangs under, the nearest first.)
local function clipsAbove(r)
    local out, depth = nil, 0
    local p = r.attachedTo and krol.backing(r.attachedTo) or nil
    while p ~= nil and depth < 32 do
        if clipOf(p) then
            out = out or {}
            out[#out + 1] = p
        end
        p = p.attachedTo and krol.backing(p.attachedTo) or nil
        depth = depth + 1
    end
    return out
end
-- (The part of the scene a record's drawing is held to, or nil for none.)
function KrolBoot.clipArea(r)
    local clips = clipsAbove(r)
    if clips == nil then return nil end
    local l, t, rr, b = -math.huge, -math.huge, math.huge, math.huge
    for _, p in ipairs(clips) do
        local c = clipOf(p)
        local m = isMatrix(p.transform) and p.transform or Matrix.identity
        local x0, y0, x1, y1 = math.huge, math.huge, -math.huge, -math.huge
        for _, corner in ipairs({ { c.left, c.top }, { c.right, c.top }, { c.left, c.bottom }, { c.right, c.bottom } }) do
            local x, y = corner[1] * m.a + corner[2] * m.c + m.tx, corner[1] * m.b + corner[2] * m.d + m.ty
            x0, y0, x1, y1 = math.min(x0, x), math.min(y0, y), math.max(x1, x), math.max(y1, y)
        end
        l, t, rr, b = math.max(l, math.ceil(x0)), math.max(t, math.ceil(y0)), math.min(rr, math.ceil(x1)), math.min(b, math.ceil(y1))
    end
    if rr < l then rr = l end
    if b < t then b = t end
    return l, t, rr, b
end
-- (While a record under a clip is drawn, every clip its own drawing sets meets that one, and clearing it puts that
-- one back.)
do
    local plainClip, held = krol.clip, nil
    function krol.clip(l, t, r, b)
        if l == nil then
            if held then return plainClip(held[1], held[2], held[3], held[4]) end
            return plainClip()
        end
        if held then
            l, t, r, b = math.max(l, held[1]), math.max(t, held[2]), math.min(r, held[3]), math.min(b, held[4])
            if r < l then r = l end
            if b < t then b = t end
        end
        return plainClip(l, t, r, b)
    end
    -- (`KrolBoot.drawClip(r)` before a record is drawn: true when its drawing is held to a clip, to be let go by
    -- `KrolBoot.drawClip(nil)` after it.)
    function KrolBoot.drawClip(r)
        if r == nil then
            held = nil
            return plainClip()
        end
        local l, t, rr, b = KrolBoot.clipArea(r)
        if l == nil then return false end
        held = { l, t, rr, b }
        plainClip(l, t, rr, b)
        return true
    end
end
-- (The pointer's passes: at a move, each clipping transformer's test made again; then whether a record is cut off
-- from the pointer by a clip above it, for the passes that ask the last move's test ("held") or not ("up").)
local clipStamp = 0
function ui.clipMove(list, x, y)
    clipStamp = clipStamp + 1
    for _, e in ipairs(list) do
        for _, p in ipairs(e.clips or {}) do
            if p.krolClipTested ~= clipStamp then
                p.krolClipTested = clipStamp
                local m = isMatrix(p.invTransform) and p.invTransform or Matrix.identity
                local px, py
                if krol.feature.pointerSrtCarry then
                    px, py = KrolBoot.srtCarry(m, x, y, true)
                else
                    px, py = x * m.a + y * m.c + m.tx, x * m.b + y * m.d + m.ty
                end
                local c = clipOf(p)
                p.krolClipIn = c == nil or (px >= c.left and px < c.right and py >= c.top and py < c.bottom)
            end
        end
    end
end
function ui.clipped(e)
    for _, p in ipairs(e.clips or {}) do
        if p.krolClipIn == false then return true end
    end
    return false
end
-- (A record's script, run as its scene's own; an error in it is the original's error line naming the script (the
-- record's field that holds it, when found), the step going on and the original ending at the next frame.)
function ui.call(u, r, f, ...)
    if type(f) ~= "function" then return nil end
    local out = inStream(r.krolStreamMadeIn, f, u, ...)
    if not out[1] then
        local name = "?"
        for k, v in pairs(r) do
            if v == f and type(k) == "string" then name = k break end
        end
        errorLine(KrolBoot.recordPath(r), string.format(word("record-errors", "run_override", "a record's script %s stopped: %s"), name, tostring(out[2])))
        return nil
    end
    return out[2]
end
-- A scene's record told OnDie as the scene ends: through the record's script call (a failure the error line above), and
-- not at all once an error line has been written and the game not yet torn down.
function KrolBoot.tellOnDie(u, r)
    if KrolBoot.errorRaised() then return end
    ui.call(u, r, r.OnDie)
end

