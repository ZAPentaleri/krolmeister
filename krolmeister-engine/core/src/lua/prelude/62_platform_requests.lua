-- Part of the Krolmeister Project (2019-2026).
-- ── for the platform ──────────────────────────────────────────────────────
-- For the platform: the player has closed its window. The game is asked to be left as its own quit button asks it.
function krol_leave()
    -- (The platform's own closing of the window leaves the first Dossier game at once, as it did before.)
    Message:Send("hide", "Engine_GameWindow", krol.feature.closeLeavesAtOnce and -1 or nil)
end
-- For the platform: where on the screen typing is going, or nothing if none is wanted.
function krol_typing()
    local box = typingBox()
    local o = box and widgetRect(box)
    if not o then return nil end
    local v = panelView(box.panel)
    return v.x + o.left * v.s, v.y + o.top * v.s, v.x + o.right * v.s, v.y + o.bottom * v.s
end

