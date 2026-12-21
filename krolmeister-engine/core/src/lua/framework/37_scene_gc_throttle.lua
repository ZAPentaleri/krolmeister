-- Part of the Krolmeister Project (2019-2026).
-- ── Scene.isGCThrottled (games 31 and 32) ──────────────────────────────────────────────────────────────────
-- In both games: each stream's own yes or no, yes as the stream is made, set by the truth of the value and read back.
-- While yes the original keeps the stream's Lua collector stopped and collects in full at each change of scene; no lets
-- it run. Every scene here shares one Lua state, whose collector runs as Lua's own: only the field is kept (the
-- collecting is no game behavior).
if krol.feature.streamGcThrottle then
    local function streamOf(t) return streamNamed(rawget(t, "streamName")) end
    setmetatable(Scene, {
        __index = function(t, k)
            if k ~= "isGCThrottled" then return nil end
            local st = streamOf(t)
            return st == nil or st.krolGcThrottled ~= false
        end,
        __newindex = function(t, k, v)
            if k ~= "isGCThrottled" then return rawset(t, k, v) end
            local st = streamOf(t)
            if st ~= nil then st.krolGcThrottled = v and true or false end
        end,
    })
end

