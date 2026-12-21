-- Part of the Krolmeister Project (2019-2026).
-- ── the hub's upkeep ───────────────────────────────────────────────────────────────────────────────────────
-- A record's end takes its aliases out of the hub: its unique alias and each one it registered. Here, as each scene is
-- made, the aliases whose record is no longer alive are taken out. The hub already passes them over (see `holderOf` in
-- framework/08_message_hub.lua), so nothing a script sees changes; kept, each would hold its record, and with it the
-- record's scene and that scene's scripts, for the rest of the session.
do
    local made = KrolBoot.sceneMade
    function KrolBoot.sceneMade(st)
        made(st)
        for name, h in pairs(Hub.aliases) do
            if h.u ~= nil and not alive(krol.backing(h.u)) then Hub.aliases[name] = nil end
        end
    end
end
