-- Part of the Krolmeister Project (2019-2026).
-- ── the frame's Override calls (games 26 to 32) ────────────────────────────────────────────────────────────
-- Games 26 to 32 alike (the same two handlers): each frame, after Game's clock and the inventory's update and before
-- the pointer's and keys' passes, first, if the window's close was asked since the last frame, every Override not done
-- is told OnExitRequest(this); then every Override not done and not paused (by itself, its parents or its stream;
-- enabled and visible are not asked) OnNewFrame(this). Both go through the records in the order they were made, across
-- every stream, each tested as it comes; their answers are not taken. The close is only told to the scripts: the
-- original leaves when a script leaves (UI_FRAME_SC asks whether to, the harness leaves).
function KrolBoot.tellOverrides(name, unpaused)
    local list = {}
    for k = 1, #streams do
        local st = streams[k]
        if not st.ended then
            for i = 1, #st.records do
                local u = st.records[i]
                local r = krol.backing(u)
                if r.kind == "Override" then list[#list + 1] = { u = u, r = r } end
            end
        end
    end
    table.sort(list, function(a, b) return (a.r.madeOrder or 0) < (b.r.madeOrder or 0) end)
    for _, e in ipairs(list) do
        local r = e.r
        if not r.done and not (unpaused and r.krolPaused == true) and type(r[name]) == "function" then
            ui.call(e.u, r, r[name])
        end
    end
end
function KrolBoot.newFrame()
    if KrolBoot.exitAsked then
        KrolBoot.exitAsked = nil
        KrolBoot.tellOverrides("OnExitRequest", false)
    end
    KrolBoot.tellOverrides("OnNewFrame", true)
end

