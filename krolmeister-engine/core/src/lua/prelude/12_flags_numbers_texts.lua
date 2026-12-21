-- Part of the Krolmeister Project (2019-2026).
-- ── flags, numbers and texts ──────────────────────────────────────────────
-- Flags are false and variables zero until a script sets them.
Flags = setmetatable({}, { __index = function() return false end })
VarTable = setmetatable({}, { __index = function() return 0 end })
-- (The first Dossier game and games 22 to 25 and 01R: VarTable is the game's own record, so every write passes its
-- setter:
-- the value is taken as a number (a number, or a text Lua reads as one; anything else is Lua's own argument error,
-- raised from the setter, so with no place), kept, and at once sent as a set value to every control bound to that
-- variable through Engine_Index, in the order bound. In the first Dossier game and game 22 the value is made whole by
-- cutting toward zero, the names are exact and a variable never set reads 0; the values live in `KrolBoot.varStore`. In
-- games 23 to 25 and 01R the value is kept as given and the names are taken in capitals (`caseless` below, VarTable
-- itself the store). The bindings (variable to control names) are in `KrolBoot.varBinds`; `KrolBoot.storeOf` gives the
-- prelude's own reads and clears the store itself.)
function KrolBoot.storeOf(t)
    if t == VarTable and KrolBoot.varStore then return KrolBoot.varStore end
    return t
end
function KrolBoot.varKey(k)
    if krol.feature.varNamesUpper and type(k) == "string" then return string.upper(k) end
    return k
end
function KrolBoot.varNumber(v)
    local n = tonumber(v)
    if n == nil then error(string.format("bad argument #3 to '?' (number expected, got %s)", type(v)), 0) end
    return n
end
function KrolBoot.sendVar(k)
    local bound = KrolBoot.varBinds and KrolBoot.varBinds[KrolBoot.varKey(k)]
    if type(bound) ~= "table" then return end
    -- (Each control's value is read as the table's lookup does, which makes the variable at 0 when it is missing.)
    for _, control in ipairs(bound) do
        local value
        if KrolBoot.varStore then
            KrolBoot.varStore[k] = KrolBoot.varStore[k] or 0
            value = KrolBoot.varStore[k]
        else
            value = VarTable[k]
        end
        Message:Send("setValue", control, value)
    end
end
-- (Every bound variable sent again, as the first Dossier game's VarTable record does after a load and at a new
-- game's player switch: the variables in byte order of their names, each one's controls in the order bound.
-- Games 22 to 25 and 01R send only from the setter and the binding: a load sends nothing.)
function KrolBoot.resendVars()
    local bound = {}
    for name in pairs(KrolBoot.varBinds or {}) do bound[#bound + 1] = name end
    table.sort(bound)
    for _, name in ipairs(bound) do KrolBoot.sendVar(name) end
end
if krol.feature.varStoreWhole then
    KrolBoot.varStore, KrolBoot.varBinds = {}, {}
    setmetatable(VarTable, {
        __index = function(_, k)
            local v = KrolBoot.varStore[k]
            if v == nil then return 0 end
            return v
        end,
        __newindex = function(_, k, v)
            local n = KrolBoot.varNumber(v)
            KrolBoot.varStore[k] = n >= 0 and math.floor(n) or math.ceil(n)
            KrolBoot.sendVar(k)
        end,
    })
elseif krol.feature.varBindsOnly then
    KrolBoot.varBinds = {}
end
-- The later games list the names of their flags, numbers and texts at start-up. A text is empty until set.
StrTable = setmetatable({}, { __index = function() return "" end })
-- (The names listed are kept as well: a new game empties the tables, and the hidden cheat dialog lists every
-- flag the game declared, set or not.)
local declared = {}
-- (Games 22 to 25 and 01R: a name is found whatever its capitals. As the original does: its flags' lookup changes the
-- name's case before searching; the scripts count on it, one testing "Got_Inv_Env_Sudoku_FL" for the flag declared and
-- set as "Got_INV_Env_Sudoku_FL". Games 23 to 25 and 01R find their numbers and texts so too; game 22 its numbers
-- by their exact names.)
-- (The Bonus Edition flag (DD-025): the flag a game's scripts read to show its preorder content, `Bonus_FL` in game 23.
-- Its first scene sets it false and nothing sets it true, so a Standard Edition copy never shows the
-- content; the makers' cheat dialog can set it. It is kept out of the table's own fields, so that every read
-- asks here: while the player's "Bonus Edition Content" setting is on (`krol.bonus_edition`, on unless the
-- platform says otherwise) it reads true; while off, it reads what the game last wrote, as in the original.
-- The other flags listed are switches the scripts set once from the bonus flag, as a game begins, and only read
-- after: so that the setting takes hold in a game saved before it was turned on, they are treated the same way.
-- `Cellphone_Enable_Games_FL`, the phone's games, is set so in game 23 and games 24 to 27, and set nowhere
-- else.)
KrolBoot.bonusFlags = { BONUS_FL = true, CELLPHONE_ENABLE_GAMES_FL = true }
KrolBoot.bonusWritten = {}
local function caseless(t, missing, strict)
    local canon = {}
    setmetatable(t, {
        __index = function(_, k)
            local up = type(k) == "string" and string.upper(k)
            if up and t == Flags and KrolBoot.bonusFlags[up] then
                if krol.bonus_edition() then return true end
                if KrolBoot.bonusWritten[up] ~= nil then return KrolBoot.bonusWritten[up] end
                return missing
            end
            local c = up and canon[up]
            -- (A declared name emptied by a new game reads as never set, under any capitals: game 24's awards test
            -- "Penny_Bonus_VT", declared "PENNY_Bonus_VT".)
            if c and c ~= k then
                local v = rawget(t, c)
                if v == nil then return missing end
                return v
            end
            -- (Games 23 to 25 and 01R: a number or a text never declared is an error.)
            if strict and up and not c then error((t == VarTable and "VarTable" or "StrTable") .. " does not have variable " .. tostring(k), 2) end
            return missing
        end,
        __newindex = function(_, k, v)
            local up = type(k) == "string" and string.upper(k)
            if up and t == Flags and KrolBoot.bonusFlags[up] then
                KrolBoot.bonusWritten[up] = v
                return
            end
            local c = up and canon[up]
            -- (Games 22 to 25 and 01R: a flag never declared is not made, only noted; a number or a text never
            -- declared, in the later games, is an error.)
            if krol.feature.undeclaredNamesNoted and up and not c then
                if t == Flags then
                    note("a flag not declared was set: " .. tostring(k))
                    return
                end
                if strict then error((t == VarTable and "VarTable" or "StrTable") .. " does not have variable " .. tostring(k), 2) end
            end
            -- (Games 23 to 25 and 01R: VarTable's setter takes the value as a number, kept as given, and
            -- sends it to the controls bound to it; see `KrolBoot.sendVar`.)
            if t == VarTable and krol.feature.varSetterSends then v = KrolBoot.varNumber(v) end
            rawset(t, c or k, v)
            if t == VarTable and krol.feature.varSetterSends then KrolBoot.sendVar(k) end
        end,
    })
    if t == VarTable then KrolBoot.varCanon = canon end
    return canon
end
local function namesInto(t, first, missing)
    declared[t] = declared[t] or {}
    local canon = nil
    return function(_, names)
        -- (Game 22's numbers are found by their exact names, a missing one reading 0 and a write making it; its later
        -- games' numbers and texts ignore capitals and must be declared.)
        local exact = krol.feature.varNamesExact and t == VarTable
        -- (Game 19's and the first Dossier game's flags the same: the flags' lookup and setting make the name's
        -- capitals large before searching. Game 19's scripts count on it: one sets "Saw_Locked_Box" and others test
        -- "Saw_Locked_box". Games 26 to 32 the same: game 26 sets "MET_DC_FL" and tests "Met_DC_FL"; games 27 to
        -- 32 write "CELLPHONE_Enable_Talk_FL" beside "Cellphone_Enable_Talk_FL".)
        local upperFlagNames = t == Flags and krol.feature.flagNamesUpper
        -- (Games 26 to 32's numbers and texts the same: game 32's scripts set "UI_MONEY_Count_VT" and add a prize to
        -- "UI_Money_Count_VT"; game 29's archive sets "COM_ArchivePassword_ST" and its keyboard takes its answer
        -- from "Com_ArchivePassword_ST".)
        local upperVarNames = (t == VarTable or t == StrTable) and krol.feature.varTableCaseless
        if (krol.feature.declaredNamesCaseless or upperFlagNames or upperVarNames) and canon == nil and not exact then
            canon = caseless(t, missing, krol.feature.undeclaredVarError and t ~= Flags)
        end
        for _, name in ipairs(names or {}) do
            declared[t][name] = true
            if canon then canon[string.upper(name)] = canon[string.upper(name)] or name end
            -- (The Bonus Edition flag is never a field of its own: see `KrolBoot.bonusFlags`.)
            local bonus = canon and t == Flags and KrolBoot.bonusFlags[string.upper(name)]
            local store = KrolBoot.storeOf(t)
            if not bonus and rawget(store, name) == nil then rawset(store, name, first) end
        end
    end
end
FlagsInit = { Create = namesInto(Flags, false, false) }
VarTableInit = { Create = namesInto(VarTable, 0, 0) }
StrTableInit = { Create = namesInto(StrTable, "", "") }

