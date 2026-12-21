-- Part of the Krolmeister Project (2019-2026).
-- ── the main stream's name ────────────────────────────────────────────────────────────────────────────────
-- (The original's main stream is "MAIN" (its text), compared without case by the scripts.)
do
    local name = word("streams", "main", mainStream.name)
    mainStream.name, Streams.mainName, Scene.streamName = name, name, name
end

