-- Part of the Krolmeister Project (2019-2026).
-- ── records the scene owns ────────────────────────────────────────────────
-- A record handed to the scene to own (games 22 to 25 and 01R): it is taken off whatever it hung on (a transformer: the
-- layouts and trays let their records go so), keeping its own transform and depth, and is put under the scene of the
-- stream calling, whose depth, pause and time it then follows. The other games do nothing.
-- (Taking a record off what carries it, a transformer or game 21's scene-graph node: its own transform and depth
-- come back.)
function KrolBoot.detachCarried(u, ar)
    local parent = ar.attachedTo and krol.backing(ar.attachedTo)
    if parent and parent.attached then
        for i = #parent.attached, 1, -1 do
            if parent.attached[i] == u then table.remove(parent.attached, i) end
        end
    end
    if ar.attachedTo ~= nil and ar.kind ~= "Transformer" then
        ar.transform = ar.ownTransform or Matrix.identity
        ar.ownTransform, ar.krolCarried, ar.krolParent = nil, nil, nil
        if ar.krolOwnZ ~= nil then ar.z, ar.krolOwnZ = ar.krolOwnZ, nil end
    end
    ar.attachedTo = nil
end
function Scene:Attach(u)
    if not krol.feature.sceneAttach or u == nil then return end
    local ar = krol.backing(u)
    if not ar then return end
    KrolBoot.detachCarried(u, ar)
    local to = streamNamed(Scene.streamName) or mainStream
    for _, st in ipairs(streams) do
        if st ~= to then
            for i = #st.records, 1, -1 do
                if st.records[i] == u then
                    table.remove(st.records, i)
                    to.records[#to.records + 1] = u
                end
            end
        end
    end
end

if krol.feature.sceneGraphNodes then
    -- Game 21's scene-graph node: `Scene:GraphNode()` makes one, hung under the calling scene (a panel of the
    -- interface's tree, with no picture of its own); `node:TransferChild(record)` takes the record off whatever it hung
    -- on and hangs it under the node, `Scene:TransferChild(record)` hangs it back under the scene. A node has two
    -- fields, `transform` (a matrix) and `z`; setting any other is an error. What hangs under a node is drawn and
    -- clicked through the node's transform after its own, its depth its own added to the node's (the interface's whole
    -- depth): carried as a transformer carries (`KrolBoot.carryAttached`). Its script still reads and sets its own
    -- transform, as the original's record getter answers it.
    local GraphNodeMeta = {}
    local function carryNode(u)
        local n = krol.backing(u)
        KrolBoot.carryAttached(u, n, n.transform, type(n.z) == "number" and n.z or nil)
    end
    GraphNodeMeta.__index = function(u, k)
        local n = krol.backing(u)
        if k == "transform" then return n.transform end
        if k == "z" then return tonumber(n.z) or 0 end
        if k == "TransferChild" then
            return function(node, child)
                local ar = child and krol.backing(child)
                if not ar then return end
                KrolBoot.detachCarried(child, ar)
                local into = krol.backing(node)
                into.attached[#into.attached + 1] = child
                ar.attachedTo = node
                ar.ownTransform = getmetatable(ar.transform) == Matrix and ar.transform or Matrix.identity
                ar.krolCarried = nil
                carryNode(node)
            end
        end
        return nil
    end
    GraphNodeMeta.__newindex = function(u, k, v)
        local n = krol.backing(u)
        if k == "transform" and getmetatable(v) == Matrix then
            n.transform = v
        elseif k == "z" and tonumber(v) then
            n.z = tonumber(v)
        elseif k ~= "transform" and k ~= "z" then
            local words = krol.program_text("graph-node-errors", "no_field")
            error(string.format((words ~= nil and words ~= "") and words or "a scene-graph node has no field %s", tostring(k)), 2)
        end
        carryNode(u)
    end
    function Scene:GraphNode()
        return krol.object({ transform = Matrix.identity, attached = {} }, GraphNodeMeta)
    end
    function Scene:TransferChild(child)
        local ar = child and krol.backing(child)
        if ar then KrolBoot.detachCarried(child, ar) end
    end
    -- (A record's `transform` read or set by a script goes through these, so that one under a node answers and takes
    -- its own transform, the carried one kept for the drawing and the click test.)
    local readRecord, writeRecord = KrolBoot.recordReader, KrolBoot.recordWriter
    local function onNode(r) return r.attachedTo ~= nil and getmetatable(r.attachedTo) == GraphNodeMeta end
    local function readOnNode(u, k)
        if k == "transform" then
            local r = krol.backing(u)
            if onNode(r) then return r.ownTransform or Matrix.identity end
            if r.transform ~= nil then return r.transform end
        end
        return readRecord(u, k)
    end
    local function writeOnNode(u, k, v)
        if k == "transform" then
            local r = krol.backing(u)
            if onNode(r) then
                r.ownTransform = v
                carryNode(r.attachedTo)
            else
                r.transform = v
            end
            return
        end
        return writeRecord(u, k, v)
    end
    krol.record_meta(RecordMeta, readOnNode, writeOnNode, { transform = true }, { transform = true })
end

