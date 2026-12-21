-- Part of the Krolmeister Project (2019-2026).
-- ── Lua as the scripts see it ─────────────────────────────────────────────
-- What the scripts are told a value's metatable is: the original's own types answer with their
-- registered names (a puzzle tells a vector from a number so, and a layout a transformer from other records); a table
-- of the scripts' own answers as Lua does. Each name is the game's own, as registered, through `KrolBoot.typeName`:
-- the record maker, the value types (games 19 to 31 and 01R the vector and matrix; game 32 its scale-turn-move kind in
-- the matrix's place, no vector), a record by its kind (the game's kind names; game 26 on, the navigation kind is
-- the hotspot's). A kind the game does not register answers with the stand-in, this project's own kind name.
do
    local raw = getmetatable
    local names = { [Vector] = KrolBoot.typeName("vector", "Vector"), [Point] = KrolBoot.typeName("point", "Point"),
                    [Rect] = KrolBoot.typeName("rect", "Rect"), [Matrix] = KrolBoot.typeName("matrix", "Matrix"),
                    [Color] = KrolBoot.typeName("color", "Color") }
    -- (Games 19 to 21: a conversation's reply, see `ConvoResponse`.)
    if KrolBoot.convoReplyMeta then names[KrolBoot.convoReplyMeta] = KrolBoot.typeName("convo_response", "ConvoResponse") end
    -- (Game 20: a Ref by the game's own name, see `Ref`.)
    if krol.feature.refTypeName then names[KrolBoot.refMeta] = KrolBoot.typeName("ref", "Ref") end
    -- (The second Dossier game: a quaternion and the helper by the game's own names, see `Quaternion`.)
    if KrolBoot.quatMeta then
        names[KrolBoot.quatMeta] = KrolBoot.quatTypeName()
        names[KrolBoot.quatHelperMeta] = KrolBoot.quatHelperTypeName()
    end
    local hotspotNamed = krol.feature.navLogicNamedHotspot
    -- (Game 32's one matrix kind is the scale-rotate-translate one; the animator's objects carry their own names, see
    -- framework/15_animator.lua.)
    if krol.feature.matrixNamedSrt then names[Vector], names[Matrix] = nil, KrolBoot.typeName("srt", "Matrix") end
    local kindNames = {}
    local function kindName(kind)
        local name = kindNames[kind]
        if name == nil then
            local key = (hotspotNamed and kind == "NavLogic") and "hotspot" or string.lower((string.gsub(kind, "(%l)(%u)", "%1_%2")))
            name = KrolBoot.typeName(key, kind)
            kindNames[kind] = name
        end
        return name
    end
    _G.getmetatable = function(v)
        if v == AR then return KrolBoot.typeName("ar", "AR") end
        local m = raw(v)
        if m == nil then return nil end
        local name = names[m]
        if name then return name end
        if m == RecordMeta then
            local r = krol.backing(v)
            return kindName(tostring(r and r.kind or ""))
        end
        return m
    end
end

-- (Games 20 to 25, 01R and the second Dossier game: a chunk a script compiles, `loadstring`, sees the globals of the script compiling it. In the
-- original every script shares one table of globals, so a chunk compiled by the query tables' lambdas finds a scene's
-- helpers, game 25's `inScene` among them; here each scene has its own, and the chunk is given the compiling script's.
-- Games 26 to 32 the same: each scene has its own Lua state there too, so a chunk compiled sees its scene's globals, as
-- game 31's puzzle framework's state actions need.)
if krol.feature.loadstringCallerGlobals then
    local raw = loadstring
    _G.loadstring = function(text, name)
        local f, why = raw(text, name)
        if f then
            -- (Level 3: through pcall, level 2 is this wrapper itself, whose globals are the prelude's; level 3 is the
            -- script that called loadstring.)
            local ok, env = pcall(getfenv, 3)
            if ok and type(env) == "table" then setfenv(f, env) end
        end
        return f, why
    end
end

-- The sorting of games 20 to 25, 01R and the second Dossier game: `table.sort(t, f)` gives a new list of t's values in order. As the
-- original does: the table and the function are both required; the indices 1 to the table's length are sorted, stably
-- (equal ones keep their order: a stable sort, by insertion up to 32 and by merging above), asking f(t, key1, t[key1],
-- key2, t[key2]) whether the first comes first, and a new table is made of t's values in that order. (The scripts'
-- query tables and a note of the makers' in game 31 use it so.) The engine's own Lua keeps Lua's sorting. (Games 26 to
-- 31 and 32 the same: their query tables need it.)
if krol.feature.tableSortNewList then
    local lib = table
    KrolBoot.luaTable = lib  -- (Lua's own library, for the framework's own sorting)
    local scripts = {}
    for k, v in pairs(lib) do scripts[k] = v end
    function scripts.sort(t, f)
        if type(t) ~= "table" then error("bad argument #1 to 'sort' (table expected, got " .. type(t) .. ")", 2) end
        if type(f) ~= "function" then error("bad argument #2 to 'sort' (function expected, got " .. type(f) .. ")", 2) end
        local n = #t
        local keys, spare = {}, {}
        for i = 1, n do keys[i] = i end
        local function before(a, b) return f(t, a, t[a], b, t[b]) and true or false end
        -- (Stable: runs of 32 put in order by insertion, then merged.)
        local run = 32
        for lo = 1, n, run do
            local hi = math.min(n, lo + run - 1)
            for i = lo + 1, hi do
                local k = keys[i]
                local j = i - 1
                while j >= lo and before(k, keys[j]) do
                    keys[j + 1] = keys[j]
                    j = j - 1
                end
                keys[j + 1] = k
            end
        end
        local width = run
        while width < n do
            for lo = 1, n, 2 * width do
                local mid, hi = math.min(n, lo + width - 1), math.min(n, lo + 2 * width - 1)
                local a, b, o = lo, mid + 1, lo
                while a <= mid and b <= hi do
                    if before(keys[b], keys[a]) then
                        spare[o] = keys[b]
                        b = b + 1
                    else
                        spare[o] = keys[a]
                        a = a + 1
                    end
                    o = o + 1
                end
                while a <= mid do spare[o] = keys[a]; a = a + 1; o = o + 1 end
                while b <= hi do spare[o] = keys[b]; b = b + 1; o = o + 1 end
            end
            keys, spare = spare, keys
            width = width * 2
        end
        local out = {}
        for i = 1, n do out[i] = t[keys[i]] end
        return out
    end
    _G.table = scripts
end

