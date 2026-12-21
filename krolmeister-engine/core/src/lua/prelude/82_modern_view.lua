-- Part of the Krolmeister Project (2019-2026).
-- ── the modern view ──────────────────────────────────────────────────────
-- In the modern presentation (DD-003) the platform shows the scene's part of the screen alone, with its own
-- controls, captions, replies, inventory, pointer and menu in place of the game's (games 22 to 25 and 01R and the games
-- after).
-- What it needs is given as the chunk engine's presentation facts are, and what is done with its controls is done
-- here as the game's own interface would do it: its buttons pressed, its items chosen, its replies picked. The
-- panels that lie within the scene's part (the inventory, journal, task list and phone) are the game's own and stay.
do
-- (The items, numbered for the platform in the order first met; a number stays with its item for the sitting.
-- Their names are told apart without regard to capitals, as the pointer shapes named for them are.)
local itemNumbers, itemNames, itemSpelled = {}, {}, {}
local function itemNumber(name)
    local key = string.lower(tostring(name))
    local n = itemNumbers[key]
    if not n then
        n = #itemNames
        itemNames[n + 1] = key
        itemNumbers[key] = n
    end
    -- (As the game's list of items spells it, where that is known: the items held are named so.)
    if held[tostring(name)] or not itemSpelled[n + 1] then itemSpelled[n + 1] = tostring(name) end
    return n
end
-- (Text for the facts: quotes, backslashes and control characters escaped; other bytes are left for the engine
-- to write out, see LuaGame::modernFacts.)
local function q(text)
    return '"' .. string.gsub(tostring(text or ""), '[%c"\\]', function(c)
        if c == '"' or c == "\\" then return "\\" .. c end
        return string.format("\\u%04x", string.byte(c))
    end) .. '"'
end
-- (A color as the facts give it, "#rrggbb"; "" for none.)
local function ink(c)
    if not isValue(c) then return '""' end
    return string.format('"#%02x%02x%02x"', math.floor(tonumber(c.r) or 0), math.floor(tonumber(c.g) or 0), math.floor(tonumber(c.b) or 0))
end
-- (The color a line of the interface is drawn in: the game's text color its last mark names, or else the thing's own.)
local function lineInk(w, mark)
    local c = mark and colors[mark] and colors[mark].normal
    if not isValue(c) then c = type(w.c.fontStates) == "table" and w.c.fontStates.normal or nil end
    return ink(c)
end

-- The scene's part of the screen, in the screen's figures.
local function viewRect()
    local vp, v = Viewport.size, sceneView
    return v.x, v.y, v.x + (vp.right - vp.left) * v.s, v.y + (vp.bottom - vp.top) * v.s
end
local function round(n) return math.floor(n + 0.5) end

-- The buttons of the game's bar that stand for its panels: each a "Show" button with a "Hide" twin in its place
-- (one of the two shown), in the strip that holds the inventory's. The platform's numbers for them: the inventory
-- 1, the journal 2, the phone 3, the task list 17, any other (game 22's GPS, game 24's coin) from 20 in order.
local barIds = { inv = 1, journal = 2, cellphone = 3, tasklist = 17 }
local function barButtons()
    local anchor = widgets["showinv"] or widgets["hideinv"]
    local out = {}
    if not anchor then return out, nil end
    local p = anchor.panel
    local extra = 20
    for _, w in ipairs(p.list) do
        local name = tostring(w.c.name or "")
        local what = string.match(name, "^Show(.+)$") or string.match(name, "^Hide(.+)$")
        if w.kind == "Button" and not w.hidden and what then
            what = string.lower(what)
            local id = barIds[what]
            if not id then id, extra = extra, extra + 1 end
            out[#out + 1] = { w = w, p = p, what = what, id = id }
        end
    end
    return out, p
end

