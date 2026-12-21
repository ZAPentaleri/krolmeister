-- Part of the Krolmeister Project (2019-2026).
-- ── transformers ──────────────────────────────────────────────────────────
-- A transformer's frame: its blends go on, and what is attached to it is put where its steps (and its
-- parents') carry it.
function work.Transformer(u, r, dt)
    -- (game 24 on, as the original does: blends run `timeMultiplier` times as fast, 1 to begin with; the
    -- crossbar puzzle's button speeds its bar so.)
    local speed = tonumber(r.timeMultiplier) or 1
    -- (Games 26 to 28: any record's stages step here, while it is not paused; see `krol.feature.stagesStepAnyRecord`.)
    if krol.feature.stagesStepAnyRecord then
        if r.paused then return end
        for i = 1, #(r.steps or {}) do
            local st = r.steps[i]
            local b = st.blend
            if b then
                b.time = b.time + dt / 1000
                st.value = KrolBoot.eased(b.from, b.to, b.time, b.length, r.krolSinLerp ~= false)
                if b.time >= b.length then
                    st.value = b.to
                    stepArrived(u, r, st)
                end
            end
        end
        if #(r.steps or {}) > 0 then KrolBoot.writeStageFields(u, r) end
        return
    end
-- (Games 29 to 32: a transformer has no work of its own; its animator steps with every record's (see framework/15_animator.lua),
-- and what hangs on it takes its transform by the tree, its own localTransform under the parent's (`refresh`), as
-- game 32 does (the transformer's update is the base step alone).)
    if KrolBoot.forFramework ~= nil then return end
    for i = 1, #(r.steps or {}) do
        local st = r.steps[i]
        local b = st.blend
        if b then
            b.time = b.time + dt / 1000 * speed
            local f = math.min(1, b.time / b.length)
            -- (Games 22 to 25 and 01R: the share of the time, from 0 to 1, is handed to the record's
            -- "<step>AffectLerp(this, t)" when it has one, and its answer taken; otherwise eased by sin(t pi / 2)
            -- unless the record's sinLerp is false.)
            if krol.feature.blendLerpScript then
                f = math.max(0, f)
                local lerp = st.name and r[tostring(st.name) .. "AffectLerp"]
                if type(lerp) == "function" then
                    local ok, v = pcall(lerp, u, f)
                    if ok and tonumber(v) then f = tonumber(v) elseif not ok then krol.log("a transformer's lerp stopped: " .. tostring(v)) end
                elseif r.sinLerp ~= false then
                    f = math.sin(f * math.pi / 2)
                end
            end
            if type(b.to) == "table" then
                st.value = { x = b.from.x + (b.to.x - b.from.x) * f, y = b.from.y + (b.to.y - b.from.y) * f }
            else
                st.value = b.from + (b.to - b.from) * f
            end
            if (krol.feature.blendEndsByTime and b.time >= b.length) or (not krol.feature.blendEndsByTime and f >= 1) then
                st.value = b.to
                stepArrived(u, r, st)
            end
        end
    end
    local m = transformerMatrix(r)
    -- (Games 20 to 25, 01R and the second Dossier game read a transformer's matrix live, from its steps: kept on the record it would be found
    -- first, by the quick way a record's own fields are read, and be a frame old when a script has just moved a step.)
    if not krol.feature.transformerMatrixLive then r.transform, r.blendedTransform = m, m end
    -- (Games 20 to 25, 01R and the second Dossier game: a transformer given a depth carries what is attached to it to that depth, added to their
    -- own:
    -- Game 21's shop promotes and demotes its shelves' items and its blocker by setting the depth of the transformers
    -- they hang on, `Z.max` or `Z.min`. Games 21, 22, 24 and D02: `Attach` links the record under the transformer, and
    -- each one's whole depth is its own plus its parent's whole depth, passed down at once; so a transformer hung on
    -- another carries its parent's depth too.)
    local z = (krol.feature.transformerCarriesDepth and type(rawget(r, "z")) == "number") and r.z or nil
    if krol.feature.transformerCarriesDepth then
        local parent = r.attachedTo and krol.backing(r.attachedTo)
        if parent and parent.kind == "Transformer" and parent.krolWholeZ then z = (z or 0) + parent.krolWholeZ end
        r.krolWholeZ = z
    end
    KrolBoot.carryAttached(u, r, m, z)
end
-- What hangs on a transformer, or on game 21's scene-graph node (`Scene:GraphNode`), is carried by it: each record's
-- own transform under the carrier's matrix `m`, and, given a depth `z`, its own depth with that added.
function KrolBoot.carryAttached(u, r, m, z)
    for i = 1, #(r.attached or {}) do
        local ar = krol.backing(r.attached[i])
        if ar and ar.kind ~= "Transformer" and ar.attachedTo == u then
            -- (Games 20 to 25, 01R and the second Dossier game: a transform the scripts gave the record since it was last carried is its own,
            -- under the transformer's: game 21's map tiles are moved and turned into place so, just after the camera
            -- took them.)
            if krol.feature.carriedKeepsOwnTransform and ar.krolCarried ~= nil and ar.transform ~= ar.krolCarried and getmetatable(ar.transform) == Matrix then
                ar.ownTransform = ar.transform
            end
            ar.transform = (ar.ownTransform or Matrix.identity) * m
            ar.krolCarried = ar.transform
            ar.krolParent = m  -- (the carrier's matrix, the record's parent transform: see `Draw:OVL`)
            if z ~= nil then
                if ar.krolOwnZ == nil then ar.krolOwnZ = tonumber(ar.z) or 0 end
                ar.z = ar.krolOwnZ + z
            end
        end
    end
end

