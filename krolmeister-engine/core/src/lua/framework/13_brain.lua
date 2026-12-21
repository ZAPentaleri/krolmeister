-- Part of the Krolmeister Project (2019-2026).
-- ── the brain (games 27 to 32) ─────────────────────────────────────────────────────────────────────────────
-- Brain_SC runs at start-up in a state of its own, its one `BrainInit:Create{ ... }` listing the game's conditions by
-- name (upper-cased: `Brain.x_br` and `Brain.X_BR` are one). Game 27's entries are { name, autoUpdated, function };
-- games 28 to 32's { id, present, name, area, writable, cached, function, description, date }, walked from the last
-- (see BrainInit:Create; game 27's a name already made not made again). A value is false, true or not yet known.
local brain = { elements = {}, order = {}, env = nil }
KrolBoot.brain = brain
-- The order of names the originals give: AllNames (27 to 32), Achievements:GetIDs (28 to 32) and Inventory:All (26 to
-- 32) sorted by byte order of the upper-cased names (`KrolBoot.byteOrder`); FilteredNames (30 to 32) the order of the
-- brain's hash table (`KrolBoot.hashOrder`): the key h, the upper-cased name's bytes as signed numbers, h = h x 31 +
-- c kept to 32 bits; the bucket the "minimal standard" step of (h xor 0xdeadbeef) and 0x7fffffff, and its low bits by
-- the table's size n (8, times 8 whenever the count over n passes 4); the names ordered by bucket, then by h
-- (unsigned). The original's table is so ordered after every insert and every growth.
function KrolBoot.byteOrder(keys, nameOf)
    local out = {}
    for i, k in ipairs(keys) do out[i] = k end
    table.sort(out, function(a, b) return string.upper(a) < string.upper(b) end)
    if nameOf then
        for i, k in ipairs(out) do out[i] = nameOf(k) end
    end
    return out
end
local function xor32(a, b)
    local r, bit = 0, 1
    for _ = 1, 32 do
        local x, y = a % 2, b % 2
        if x ~= y then r = r + bit end
        a, b, bit = (a - x) / 2, (b - y) / 2, bit * 2
    end
    return r
end
function KrolBoot.hashOrder(keys)
    local n = 8
    while #keys / n > 4 do n = n * 8 end
    local h, bucket = {}, {}
    for _, k in ipairs(keys) do
        local v = 0
        local up = string.upper(k)
        for i = 1, #up do
            local c = string.byte(up, i)
            if c >= 128 then c = c - 256 end
            v = (v * 31 + c) % 4294967296
        end
        local x = xor32(v, 0xdeadbeef) % 2147483648
        local pm = 16807 * (x % 127773) - 2836 * math.floor(x / 127773)
        if pm < 0 then pm = pm + 2147483647 end
        h[k], bucket[k] = v, pm % n
    end
    local out = {}
    for i, k in ipairs(keys) do out[i] = k end
    table.sort(out, function(a, b)
        if bucket[a] ~= bucket[b] then return bucket[a] < bucket[b] end
        return h[a] < h[b]
    end)
    return out
end
-- (A function that fails is the original's error line under the brain's caption: the original ends at the next frame.)
local function brainError(name, why)
    errorLine(word("brain", "global", ""), string.format(word("brain", "function_failed", "the brain's %s stopped: %s"), name, tostring(why)))
end
if krol.feature.brainFlags then
    BrainInit = {}
    function BrainInit:Create(list)
        for _, e in ipairs(type(list) == "table" and list or {}) do
            if type(e) == "table" then
                if krol.feature.brainCreateFirstKept then
                    local line = debug.getinfo(2, "l")
                    line = line and line.currentline or 0
                    if e[1] == nil or e[2] == nil or e[3] == nil then raise("brain", "few_fields", "entry near line %i lacks a field", line) end
                    if type(e[3]) ~= "function" then raise("brain", "no_function", "entry near line %i has no function", line) end
                    local key = string.upper(tostring(e[1]))
                    if not brain.elements[key] then
                        brain.elements[key] = { name = tostring(e[1]), writable = false, cached = not e[2], f = e[3], value = 2 }
                        brain.order[#brain.order + 1] = key
                    end
                end
            end
        end
        if krol.feature.brainCreateFirstKept then return end
        -- Games 28 to 32: the entries kept, then walked from the last to the first; an entry whose second field is not
        -- true, or whose id (its GUID) was taken already, is passed over; else the element of its upper-cased name is
        -- made or wholly written over (name, writable, cached, function, description) and the id taken. So one id
        -- listed again keeps its last entry, and a name renamed under the same id is not made.
        local entries = {}
        for _, e in ipairs(type(list) == "table" and list or {}) do
            if type(e) == "table" then entries[#entries + 1] = e end
        end
        local taken = {}
        for i = #entries, 1, -1 do
            local e = entries[i]
            local id = e[1]
            if not (id ~= nil and taken[tostring(id)]) and e[2] then
                local key = string.upper(tostring(e[3]))
                local writable = e[5] ~= false
                brain.elements[key] = { name = tostring(e[3]), id = id, writable = writable, cached = e[6] ~= false,
                                        description = e[8], value = writable and 0 or 2,
                                        f = (not writable) and e[7] or nil }
                if id ~= nil then taken[tostring(id)] = true end
            end
        end
        -- (AllNames and FilteredNames put the names in the original's orders, see `KrolBoot.byteOrder`.)
        local listed = {}
        for _, e in ipairs(entries) do
            local key = string.upper(tostring(e[3]))
            if brain.elements[key] and not listed[key] then
                listed[key] = true
                brain.order[#brain.order + 1] = key
            end
        end
    end
    -- A reading: an unknown name is false; a writable one its value; a computed one not cached, or cached and not yet
    -- known (and in game 27 every auto-updated one), is worked out by its function in the brain's state, the answer
    -- taken as a yes or no and kept. A function that fails is the original's error line (`brainError`) and the value is
    -- left as it was: a cached one never worked out stays unknown and reads false, any other reads its last good value
    -- until the original ends at the next frame.
    local function compute(el)
        local ok, v = false, nil
        if type(el.f) == "function" then ok, v = pcall(el.f) end
        if not ok then
            brainError(el.name, v)
            return
        end
        -- (A change of a kept value is a write to the game's store: it marks needsSave.)
        local now = v and 1 or 0
        if el.value ~= now then KrolBoot.needsSave = true end
        el.value = now
    end
    local function read(key)
        local el = brain.elements[key]
        if el == nil then return false end
        if el.writable then return el.value == 1 end
        if not (el.cached and el.value ~= 2) then compute(el) end
        return el.value == 1
    end
    local function known(name)
        local el = brain.elements[string.upper(tostring(name))]
        if el == nil then raise("brain", "no_flag_named", "unknown brain entry %s", tostring(name)) end
        return el
    end
    local methods = {}
    function methods:AllNames()
        return KrolBoot.byteOrder(brain.order, function(key) return brain.elements[key].name end)
    end
    function methods:Contains(name) return brain.elements[string.upper(tostring(name))] ~= nil end
    -- (The names that begin with the first text and end with the second, either left out, compared without case: each
    -- upper-cased first.)
    function methods:FilteredNames(prefix, suffix)
        local out = {}
        local pre = prefix ~= nil and string.upper(tostring(prefix)) or nil
        local suf = suffix ~= nil and string.upper(tostring(suffix)) or nil
        for _, key in ipairs(krol.feature.brainNamesHashOrder and KrolBoot.hashOrder(brain.order) or brain.order) do
            local name = brain.elements[key].name
            local up = string.upper(name)
            local okPre = pre == nil or string.sub(up, 1, #pre) == pre
            local okSuf = suf == nil or suf == "" or string.sub(up, -#suf) == suf
            if okPre and okSuf then out[#out + 1] = name end
        end
        return out
    end
    function methods:IsCached(name)
        local el = brain.elements[string.upper(tostring(name))]
        return el ~= nil and el.cached
    end
    function methods:IsWritable(name)
        local el = brain.elements[string.upper(tostring(name))]
        return el ~= nil and el.writable
    end
    -- (The entry's description, the condition's logic in words; an unknown name the original's error. Game 27 has no
    -- Logic, see its own methods below.)
    function methods:Logic(name)
        return known(name).description
    end
    -- `OverrideFromCheat(name, v)`: the name by Lua's string check (a number taken as its text), the value by its
    -- truth.
    -- Game 27: an unknown name or an auto-updated (not cached) one does nothing, else the value is set and marks
    -- needsSave; 28 to 32: the original's three refusals first.
    function methods:OverrideFromCheat(...)
        local name, v = ...
        if type(name) == "number" then name = tostring(name) end
        if type(name) ~= "string" then
            KrolBoot.typeError(2, 1, "OverrideFromCheat", "string", name, select("#", ...) > 0)
        end
        local key = string.upper(name)
        local el = brain.elements[key]
        if krol.feature.brainCheatOverrideQuiet then
            if el == nil or not el.cached then return end
            el.value = v and 1 or 0
            KrolBoot.needsSave = true
            return
        end
        if el == nil then raise("flags", "no_flag", "unknown flag entry %s", tostring(name)) end
        if el.writable then raise("brain", "writable", "brain entry %s is set by the scripts, not computed", tostring(name)) end
        if not el.cached then raise("brain", "not_cached", "brain entry %s is computed each time it is read", tostring(name)) end
        el.value = v and 1 or 0
        KrolBoot.needsSave = true
    end
    -- `Update(name)`: a name missing or not a text is the Lua library's own argument error, as the original takes it by
    -- Lua's type check (game 27 the same). Games 28 to 32: an unknown, a writable or a computed name not cached is the
    -- original's error; else it is worked out again at once. Game 27: an unknown name does nothing, a known one is
    -- worked out at once.
    function methods:Update(...)
        local name = ...
        if type(name) ~= "string" then KrolBoot.typeError(2, 1, "Update", "string", name, select("#", ...) > 0) end
        if krol.feature.brainUpdateUnknownQuiet then
            local el = brain.elements[string.upper(name)]
            if el then compute(el) end
            return
        end
        local el = known(name)
        if el.writable then raise("brain", "writable", "brain entry %s is set by the scripts, not computed", tostring(name)) end
        if not el.cached then raise("brain", "not_cached", "brain entry %s is computed each time it is read", tostring(name)) end
        compute(el)
    end
    -- (Game 27's brain answers four methods only, `IsAutoUpdated` the opposite of cached, and a key first as an
    -- element's name: any other key is the original's Lua error. Its OverrideFromCheat above.)
    if krol.feature.brainFewMethods then
        function methods:IsAutoUpdated(name)
            local el = brain.elements[string.upper(tostring(name))]
            return el ~= nil and not el.cached
        end
        methods.IsWritable, methods.Logic, methods.Contains, methods.FilteredNames, methods.IsCached = nil, nil, nil, nil, nil
    end
    Brain = setmetatable({}, {
        __index = function(_, k)
            if krol.feature.brainNamesAsKeys then
                local key = string.upper(tostring(k))
                if brain.elements[key] then return read(key) end
                if methods[k] then return methods[k] end
                raise("brain", "no_logic", "unknown brain entry %s", tostring(k))
            end
            if methods[k] then return methods[k] end
            return read(string.upper(tostring(k)))
        end,
        -- (Writing is for writable names only; any other is an error with the original's words, an unknown name among
        -- them.)
        __newindex = function(_, k, v)
            local el = brain.elements[string.upper(tostring(k))]
            if el == nil or not el.writable then raise("brain", "not_writable", "brain entry %s cannot be set by the scripts", tostring(k)) end
            el.value = v and 1 or 0
            KrolBoot.needsSave = true
        end,
    })
end
-- The brain made again from Brain_SC (a new game or a load destroys it and runs the start-up step again).
local brainScript = nil
local function makeBrain()
    if not krol.feature.brainFlags or brainScript == nil then return end
    brain.elements, brain.order = {}, {}
    brain.env = ownState()
    krol.include(brainScript, "", brain.env)
end
-- Its save: the writable names that are true and the cached names whose value is known (game 27: the cached ones
-- known), under the original's key "Brains"; on a load, after Brain_SC has run, those still writable or cached take
-- their value and the rest are dropped. (Kept by name in Krolmeister's own save.)
local function brainKey() return word("brain", "save_key", "krol-brain") end
local function brainSaved()
    local out = {}
    for key, el in pairs(brain.elements) do
        if (el.writable and el.value == 1) or (el.cached and not el.writable and el.value ~= 2) then out[key] = el.value == 1 end
    end
    return out
end
local function brainRestore(saved)
    for key, v in pairs(type(saved) == "table" and saved or {}) do
        local el = brain.elements[key]
        if el and (el.writable or el.cached) then el.value = v and 1 or 0 end
    end
end

