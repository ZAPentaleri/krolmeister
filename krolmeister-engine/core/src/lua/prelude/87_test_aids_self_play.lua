-- Part of the Krolmeister Project (2019-2026).
-- ── test aids ─────────────────────────────────────────────────────────────
local smoothieAsked, smoothieTimes = nil, 0  -- (for the test aid: the bin last asked for, and how often running)
local wayScene, wayTries = nil, 0  -- (for the test aid: the ways on tried in a scene, in turn)
-- (For the test aid: a box's buttons, and how many presses it has had.)
local boxScene, boxCount, boxPresses = nil, 0, 0
local wallRec, wallTries = nil, 0  -- (for the test aid: a screen-wide place in front, and how often it has been met)
local frontRec, frontTries = nil, 0  -- (for the test aid: the same front button pressed again and again)
local keyScene, keyLast = nil, 0  -- (for the test aid: the last of a set of keys pressed)
-- (Keys pressed in an order that is learned: see the aid.)
local keyKnown, keyAt, keyTry, keyWas, keyWarm, keyBase = {}, 0, 1, nil, 0, nil
local autoMade = {}   -- (and how often each pairing's second thing has been clicked, by scene)
local autoRests = {}  -- (and for how many turns a pairing turned down is being left alone)
-- (For the test aid: how often each pairing has been tried, so one the game turns down is not tried for ever.)
local autoTries = {}
-- The self-playing aid's own source of chance (1 to n): not the scripts' math.random, whose run of numbers
-- the game draws from too, and which must be the same when a recorded run is gone again without the aid.
local autoSeed = 12345
function autoChance(n)
    autoSeed = (autoSeed * 1103515245 + 12345) % 2147483648
    return math.floor(autoSeed / 65536) % n + 1
end

-- (A test aid: the globals of the scene the game's own stream is in, for a test's line of Lua to run in.)
-- (KrolBoot.debugStream: the stream a test's lines run in, if not the main one; krol_debug_use sets it.)
function krol_debug_env()
    local st = KrolBoot.debugStream and streamNamed(KrolBoot.debugStream)
    if st and st.globals then return st.globals end
    return mainStream.globals or _G
end
function krol_debug_use(name) KrolBoot.debugStream = name end
-- (The streams as they stand: name, scene, and "paused" or "ended"; and a saved game written or read, for tests.)
function krol_debug_streams()
    local out = {}
    for i = 1, #streams do
        local st = streams[i]
        out[#out + 1] = st.name .. ":" .. tostring(st.scene) .. (st.paused and "(paused)" or "") .. (st.ended and "(ended)" or "")
    end
    return table.concat(out, ", ")
end
-- (The streams in the order they are updated, each with its scene, layer (games 19 and 20), share of depth and whether
-- it hears the pointer; and, after `krol_debug_layers(true)` and a frame, the streams in the order their records were
-- drawn.)
function krol_debug_layers(watch)
    if watch then KrolBoot.drawnWatch = {} return "" end
    local from = KrolBoot.captureFrom(false)
    local out = {}
    for _, i in ipairs(KrolBoot.workOrder()) do
        local st = streams[i]
        out[#out + 1] = st.name .. ":" .. tostring(st.scene) .. " layer " .. tostring(st.layer or 0) .. " share " .. tostring(KrolBoot.streamShare(i))
            .. (KrolBoot.hears(i, from) and "" or " deaf") .. (st.ended and " (ended)" or "")
    end
    local text = table.concat(out, ", ")
    if KrolBoot.drawnWatch then
        text = text .. " | drawn: " .. table.concat(KrolBoot.drawnWatch, ", ")
        KrolBoot.drawnWatch = nil
    end
    return text
end
function krol_debug_save(name) return saveGame(name, true) end
function krol_debug_load(name)
    -- (Games 26 to 32: loaded as the game's own Game:Load loads, at the next frame's first step after the game left is
    -- torn down, see `KrolBoot.loadSavedGame`; false where no such save is kept or a new game, load or exit is
    -- pending.)
    if KrolBoot.loadSavedGame then
        if KrolBoot.pendingBusy() or krol.save_read("player-" .. tostring(name)) == "" then return false end
        KrolBoot.pending.load = name
        return true
    end
    return loadGame(name, false)
end
-- (And the records of the game's own stream, as the engine keeps them, of one kind or all.)
function krol_debug_records(kind, stream)
    local out = {}
    local st = stream and streamNamed(stream) or mainStream
    for _, u in ipairs(st.records) do
        local r = krol.backing(u)
        if kind == nil or r.kind == kind then out[#out + 1] = r end
    end
    return out
end

-- (The test aid's step for a conversation asking for a reply: true and the place when one is to be clicked.)
function KrolBoot.aidReply(sc2scr)
    -- A conversation asking for a reply: the reply the game's own script will take as right (the one its
    -- current step has a next step for) is the place.
    for i = 1, #mainStream.records do
        local rec = mainStream.records[i]
        local r = krol.backing(rec)
        -- (The second Dossier game's conversation takes its messages as "ConvoPuzzleAR".)
        if (r.messagingName == "ConvoPuzzle" or r.messagingName == "ConvoPuzzleAR") and r.krolActive and type(r.activeNode) == "table" and type(r.activeNode.answers) == "table"
           and type(r.activeNode.next) == "table" and type(r.answerHighs) == "table" and r.externalPause ~= true then
            for n, key in pairs(r.activeNode.answers) do
                local high = r.answerHighs[n]
                if r.activeNode.next[key] ~= nil and high ~= nil then
                    local ok, o = pcall(function() return high.onScreen end)
                    if ok and isValue(o) and o.right > o.left then
                        local cx, cy = sc2scr(math.floor((o.left + o.right) / 2), math.floor((o.top + o.bottom) / 2))
                        return true, cx, cy, "reply " .. tostring(n)
                    end
                end
            end
        end
    end
end
-- The lock-picking game (a record that follows the pointer and has a grid to fill and a pattern to make):
-- the pattern is built at the left of the board, one block at a time, each dropped on the column whose next
-- block it is; a block of no use just now is dropped at the right, out of the pattern's way. What the pattern
-- is, and what lies in the board, are read from the game's own grids each time.
function KrolBoot.aidLockMove(r)
    if r.externalPause == true or r.frozenInput or r.frozenMatch then return nil, nil, "lock: held" end
    local grid, goal, dis = r.gameGrid, r.goalGrid, r.activeDis
    local function kind(cell)
        if cell == nil or cell:IsEmpty() then return nil end
        local list = cell.objList
        local t = list and list[1] and list[1].type or "?"
        -- (The shade that shows where the block would land is in the grid too, as a kind below zero.)
        if type(t) == "number" and t < 0 then return nil end
        return t
    end
    local function stack(cells, rows, column)
        local found = {}
        for row = rows, 1, -1 do
            local t = cells[row] and kind(cells[row][column])
            if t == nil then break end
            found[#found + 1] = t
        end
        return found
    end
    local rows, columns = grid:Rows(), grid:Columns()
    -- (The pattern wanted now is the first four rows and columns of the game's grid of patterns.)
    local goalRows, goalColumns = math.min(goal:Rows(), 4), math.min(goal:Columns(), 4)
    local want, have = {}, {}
    for c = 1, goalColumns do want[c] = stack(goal.cells, goalRows, c) end
    for c = 1, columns do have[c] = stack(grid.cells, rows, c) end
    local mine = kind(r.current.grid.cells[1][1])
    local o = dis.onScreen
    local wide = (o.right - o.left) / columns
    local function at(column) return math.floor(o.left + (column - 0.5) * wide), 300 end
    -- The pattern may be made anywhere along the board: the place for it is where what already lies in its
    -- four columns is the start of what is wanted there, the furthest-on such place first.
    local best, bestDone = nil, -1
    for start = 0, columns - goalColumns do
        local done, fine = 0, true
        for c = 1, goalColumns do
            local lying = have[start + c]
            for n = 1, #lying do
                if lying[n] ~= want[c][n] then fine = false end
            end
            done = done + #lying
        end
        if fine and done > bestDone then best, bestDone = start, done end
    end
    local said = {}
    for c = 1, goalColumns do said[#said + 1] = table.concat(want[c], "") .. "/" .. table.concat(have[(best or 0) + c], "") end
    local label = "lock: block " .. tostring(mine) .. " at " .. tostring(best) .. " want/have " .. table.concat(said, " ")
    if best then
        for c = 1, goalColumns do
            if want[c][#have[best + c] + 1] == mine then
                local x, y = at(best + c)
                return x, y, label .. " -> column " .. (best + c)
            end
        end
    end
    -- A block of no use just now is changed for one of those waiting that is of use, by clicking it.
    if best and type(r.swapHot) == "table" and r.queueGrid then
        -- (The blocks waiting sit in every other row of their grid: the game's own change-over reads them so.)
        for n = 1, #r.swapHot do
            local row = r.queueGrid.cells[2 * n - 1]
            local waiting = row and kind(row[1])
            local hot = r.swapHot[n]
            if waiting ~= nil and hot ~= nil then
                for c = 1, goalColumns do
                    if want[c][#have[best + c] + 1] == waiting then
                        local ok, o = pcall(function() return hot.onScreen end)
                        if ok and isValue(o) then
                            return math.floor((o.left + o.right) / 2), math.floor((o.top + o.bottom) / 2), label .. " -> change for waiting block " .. n
                        end
                    end
                end
            end
        end
    end
    -- A block of no use just now goes on the lowest column well clear of the pattern's place.
    local low, lowest = nil, nil
    for c = columns, 1, -1 do
        local clear = best == nil or c > best + goalColumns + 1 or c < best
        if clear and (lowest == nil or #have[c] < lowest) then low, lowest = c, #have[c] end
    end
    if low == nil then return nil, nil, label .. " (nowhere to put it)" end
    local x, y = at(low)
    return x, y, label .. " -> aside, column " .. low
end
-- The smoothie game (a record with bins of ingredients, glasses and orders): the first order still wanted is
-- made in a glass it can be made in, by picking the bin of an ingredient the glass still lacks and then
-- clicking the glass over a column of it with room. What an order asks for and what a glass holds are read
-- from the game each time.
function KrolBoot.aidSmoothieMove(r)
    local function middle(o) return math.floor((o.left + o.right) / 2), math.floor((o.top + o.bottom) / 2) end
    local function holds(cup)
        local have, said = {}, {}
        local grid = cup.grid
        local room = nil  -- the first column of the glass with room in it
        for column = 1, grid:Columns() do
            local cell = grid.cells[1] and grid.cells[1][column]
            if room == nil and cell and cell:IsEmpty() then room = column end
        end
        for row = 1, grid:Rows() do
            for column = 1, grid:Columns() do
                local cell = grid.cells[row] and grid.cells[row][column]
                if cell and not cell:IsEmpty() then
                    local t = cell.objList and cell.objList[1] and cell.objList[1].type
                    if t ~= nil then
                        have[t] = (have[t] or 0) + 1
                        said[#said + 1] = tostring(t)
                    end
                end
            end
        end
        return have, table.concat(said, ""), room, grid:Columns(), grid:Rows() * grid:Columns() - (have.blank or 0)
    end
    -- Every order still wanted is weighed against every glass in reach that it can be made in; the pairing
    -- that needs the fewest clicks is worked on (a glass already begun before an empty one, and among empty
    -- ones the one with furthest still to travel: they go leftwards).
    local best = nil
    for _, order in pairs(r.recipe) do
        local wanted = krol.backing(order)
        if not wanted.done and not wanted.matches and type(wanted.counts) == "table" then
            for _, cup in pairs(r.cups) do
                local c = krol.backing(cup)
                local o = c.ovl and c.ovl.onScreen
                if isValue(o) and (o.left + o.right) / 2 > 190 and (o.left + o.right) / 2 < 530 and c.krolActive and not c.matches and not c.done then
                    local have, said, room, columns, space = holds(cup)
                    -- (A glass counts for an order when it is full and holds the order's ingredients in the order's
                    -- proportions: a glass of two takes half an order of four, one of six half as much again.)
                    local asked = 0
                    for kind, n in pairs(wanted.counts) do
                        if kind ~= "blank" then asked = asked + n end
                    end
                    local share = asked > 0 and space / asked or 0
                    local fits, lacking, clicks = share > 0, {}, 0
                    local need = {}
                    for kind, n in pairs(wanted.counts) do
                        if kind ~= "blank" then
                            need[kind] = n * share
                            if need[kind] ~= math.floor(need[kind]) then fits = false end
                        end
                    end
                    for kind, n in pairs(have) do
                        if kind ~= "blank" and n > (need[kind] or 0) then fits = false end
                    end
                    local held = false
                    for kind, n in pairs(need) do
                        if n > (have[kind] or 0) and r.buttons[kind] then
                            lacking[#lacking + 1] = kind
                            clicks = clicks + (n - (have[kind] or 0)) + 1
                            if kind == r.pieceType then held = true end
                        end
                    end
                    table.sort(lacking)
                    if fits and #lacking > 0 and room then
                        if held then clicks = clicks - 1 end
                        local value = clicks * 1000 - (said ~= "" and 500 or 0) - o.left
                        if best == nil or value < best.value then
                            best = { value = value, c = c, said = said, room = room, columns = columns, lacking = lacking }
                        end
                    end
                end
            end
        end
    end
    if best then
        local c, lacking = best.c, best.lacking
        local label = "smoothie: glass holds [" .. best.said .. "], lacks " .. table.concat(lacking, ",") .. ", bin " .. tostring(r.pieceType)
        for _, kind in ipairs(lacking) do
            if kind == r.pieceType then
                smoothieAsked, smoothieTimes = nil, 0
                -- (An ingredient falls down the column of the glass the pointer is over.)
                local x, y = middle(c.ovl.onScreen)
                local o = c.displayGrid and c.displayGrid.onScreen
                if isValue(o) then x = math.floor(o.left + (best.room - 0.5) * (o.right - o.left) / best.columns) end
                return x, y, label .. " -> the glass, column " .. tostring(best.room)
            end
        end
        -- (A bin that will not be picked, as in the game's lesson, gives way to the next one lacking.)
        local pick = lacking[1]
        if smoothieAsked ~= nil and smoothieTimes >= 2 then
            for n, kind in ipairs(lacking) do
                if kind == smoothieAsked then pick = lacking[n % #lacking + 1] end
            end
            smoothieTimes = 0
        end
        if pick == smoothieAsked then smoothieTimes = smoothieTimes + 1 else smoothieAsked, smoothieTimes = pick, 1 end
        local x, y = middle(r.buttons[pick].onScreen)
        return x, y, label .. " -> bin " .. pick
    end
    return nil, nil, "smoothie: nothing to do"
end
-- The data-mine game (a record that follows the pointer, with a board that slides away to the left and a piece
-- held above it): the piece is dropped where it leaves the fewest gaps under it, the further left and the
-- lower the better; if the piece waiting would leave fewer, the two are changed over first. Where a piece
-- would land is worked out from the game's own grids each time. (It does not turn pieces.)
function KrolBoot.aidDataMove(r)
    if r.externalPause == true or r.frozenInput then return nil, nil, "data: held" end
    local grid, active = r.gameGrid, r.activeGrid
    local rows, columns = grid:Rows(), grid:Columns()
    local function kind(cell)
        if cell == nil or cell:IsEmpty() then return nil end
        local list = cell.objList
        return list and list[1] and list[1].type or 0
    end
    -- The board, the shade of the piece left out; and how far the board's columns are from the piece's.
    local filled, shade = {}, nil
    for row = 1, rows do
        filled[row] = {}
        for column = 1, columns do
            local t = grid.cells[row] and kind(grid.cells[row][column])
            if type(t) == "number" and t < 0 then
                if shade == nil or column < shade then shade = column end
            elseif t ~= nil then
                filled[row][column] = true
            end
        end
    end
    local function shape(g)
        local cells, least = {}, nil
        for row = 1, g:Rows() do
            for column = 1, g:Columns() do
                if g.cells[row] and kind(g.cells[row][column]) ~= nil then
                    cells[#cells + 1] = { row = row, column = column }
                    if least == nil or column < least then least = column end
                end
            end
        end
        return cells, least
    end
    local piece, pieceLeft = shape(active)
    if #piece == 0 then return nil, nil, "data: no piece" end
    local visible = active:Columns()
    local offset = (shade and (shade - pieceLeft)) or (columns - visible)
    -- Where a shape lands with its left edge on a column of the board, and the gaps it leaves under it.
    local held = active:Rows()
    local function land(cells, left, onto)
        local drop = nil
        for _, c in ipairs(cells) do
            local column = onto + (c.column - left)
            if column < 1 or column > columns then return nil end
            local free = 0
            for row = 1, rows do
                if filled[row][column] then break end
                free = row
            end
            -- (How far this cell can fall: the piece is held above the board, its grid's last row just over the
            -- board's first.)
            local can = free - (c.row - held)
            if drop == nil or can < drop then drop = can end
        end
        if drop == nil or drop < 0 then return nil end
        drop = drop - held
        local gaps, lowest = 0, 0
        local taken = {}
        for _, c in ipairs(cells) do
            if c.row + drop < 1 then return nil end  -- (it would stand out above the board)
            taken[(c.row + drop) * 100 + onto + (c.column - left)] = true
            if c.row + drop > lowest then lowest = c.row + drop end
        end
        for _, c in ipairs(cells) do
            local column = onto + (c.column - left)
            for row = c.row + drop + 1, rows do
                if filled[row][column] then break end
                if not taken[row * 100 + column] then gaps = gaps + 1 end
            end
        end
        return gaps, lowest
    end
    local function best(cells, left)
        local score, at = nil, nil
        -- (Only columns that are in view and not about to slide away.)
        for onto = offset + 2, offset + visible do
            local gaps, lowest = land(cells, left, onto)
            if gaps then
                local value = gaps * 1000 + (onto - offset) * 3 - lowest * 10
                if score == nil or value < score then score, at = value, onto end
            end
        end
        return score, at
    end
    local score, at = best(piece, pieceLeft)
    local label = "data: piece of " .. #piece .. ", board " .. offset
    if r.nextGrid and r.swapHot then
        local waiting, waitingLeft = shape(r.nextGrid)
        if #waiting > 0 then
            local other = best(waiting, waitingLeft)
            if other and (score == nil or math.floor(other / 1000) < math.floor(score / 1000)) then
                local ok, o = pcall(function() return r.swapHot.onScreen end)
                if ok and isValue(o) then
                    return math.floor((o.left + o.right) / 2), math.floor((o.top + o.bottom) / 2), label .. " -> change for the waiting piece"
                end
            end
        end
    end
    if at == nil then return nil, nil, label .. " (nowhere to put it)" end
    local o = r.activeDis.onScreen
    local wide = (o.right - o.left) / visible
    local px = krol.pointer()
    -- The piece is steered by its shade: the pointer is moved by as many columns as the shade is from where
    -- the piece should land, and the piece is dropped only once the shade is there.
    if shade ~= nil and shade == at then
        return px, 260, label .. " -> drop at column " .. (at - offset) .. " (" .. math.floor(score / 1000) .. " gaps)"
    end
    local x
    if shade ~= nil and px >= o.left and px < o.right then
        x = px + (at - shade) * wide
    else
        x = o.left + (math.max(1, math.min(visible, at - offset + (r.activeLocale - pieceLeft))) - 0.5) * wide
    end
    x = math.floor(math.max(o.left + 2, math.min(o.right - 2, x)))
    return x, 260, label .. " -> toward column " .. (at - offset) .. " (move only)"
end
-- The bombs game (a record whose play area keeps a board of rocks, bombs and fuses, and a bomb to drop): a
-- rock goes when two bombs and a fuse of one color lie joined to it, so each color is given a rock of its
-- own and its pieces are dropped onto that rock one on another; a piece with no rock to go to is dropped
-- where it is least in the way. What lies in the board is read from the game each time.
function KrolBoot.aidBombsMove(area)
    if area.done or area.freeze then return nil, nil, "bombs: held" end
    local g = krol.backing(area.grid)
    local mine = krol.backing(area.cursorBomb)
    if mine.Object_State ~= "still" then return nil, nil, "bombs: the piece is moving" end
    local wide, tall = g.xCells, g.yCells
    local function at(row, column)
        local obj = g.dataTable[row * wide + column]
        if obj == nil then return nil end
        local ok, b = pcall(krol.backing, obj)
        if not ok or type(b) ~= "table" or b.Object_Type == nil or b.Object_Type == "empty" then return nil end
        return b
    end
    local best, bestScore, bestWhy = nil, nil, nil
    for column = 1, wide do
        local top = nil  -- the first row down the column with something in it
        for row = 0, tall - 1 do
            if at(row, column) then top = row break end
        end
        local score, why = nil, nil
        if top == nil then
            score, why = 10 + tall, "an empty column"
        elseif top >= 1 then
            local first = at(top, column)
            if first.Object_Type == "rock" then
                -- (A fresh rock: worth starting on if there is room for the three pieces above it.)
                if top >= 3 then score, why = 500, "a fresh rock" else score, why = 5, "a rock with no room" end
            else
                -- (Pieces of one color lying on a rock are a group on its way.)
                local bombs, fuses, row, color = 0, 0, top, first.Object_Index
                while row < tall do
                    local b = at(row, column)
                    if not b or (b.Object_Type ~= "bomb" and b.Object_Type ~= "fire") or b.Object_Index ~= color then break end
                    if b.Object_Type == "bomb" then bombs = bombs + 1 else fuses = fuses + 1 end
                    row = row + 1
                end
                local under = row < tall and at(row, column) or nil
                local piece = first.Object_Type == "bomb" or first.Object_Type == "fire"
                if not piece then
                    score, why = 20 + top, "a heap"
                elseif under and under.Object_Type == "rock" and color == mine.Object_Index and (mine.Object_Type == "bomb" or mine.Object_Type == "fire") then
                    local lacks = math.max(0, 2 - bombs) + math.max(0, 1 - fuses)
                    local helps = (mine.Object_Type == "bomb" and bombs < 2) or (mine.Object_Type ~= "bomb" and fuses < 1)
                    if helps and top >= lacks then score, why = 1000 - lacks, "its own color's group"
                    elseif top > lacks then score, why = 300, "its own color's group, to spare" end
                elseif under and under.Object_Type == "rock" then
                    score, why = 1, "another color's group"
                else
                    score, why = 20 + top, "a heap"
                end
            end
        end
        -- (A crate, in the duel, is neither bomb nor fuse: it goes on a heap or an empty column, never on a rock.)
        if mine.Object_Type ~= "bomb" and mine.Object_Type ~= "fire" and score ~= nil and score >= 300 then score = 2 end
        if score ~= nil and (bestScore == nil or score > bestScore) then best, bestScore, bestWhy = column, score, why end
    end
    if best == nil then return nil, nil, "bombs: nowhere to drop" end
    -- (A color that has a group begun does not start another on a fresh rock.)
    local sc = g.screenCoords
    local left = area.cursorArea.left
    local x = math.floor(left + (best - 0.5) * (g.cellSize + g.cellGap))
    return x, math.floor((area.cursorArea.top + area.cursorArea.bottom) / 2), "bombs: " .. tostring(mine.Object_Type) .. " of color " .. tostring(mine.Object_Index) .. " -> column " .. best .. " (" .. bestWhy .. ")"
end
-- (The test aid's step for the opened goal panel: true and the place when it is to be closed.)
function KrolBoot.aidGoalPanelClose()
    -- The goal panel opened out is closed again before anything else.
    for i = 1, #panels do
        local q = panels[i]
        if q.visible and q.enabled then
            for j = 1, #q.list do
                local w = q.list[j]
                if w.kind == "Button" and not w.hidden and w.enabled and w.c.name == "ExpandedGoalClose" and widgetRect(w) then
                    local o = widgetRect(w)
                    return true, math.floor((o.left + o.right) / 2), math.floor((o.top + o.bottom) / 2), "the opened goal panel, to close it"
                end
            end
        end
    end
end
-- (The test aid's place to click with a place as large as the screen in front.)
function KrolBoot.aidScreenWidePlace(front)
    if wallRec == front.rec then wallTries = wallTries + 1 else wallRec, wallTries = front.rec, 1 end
    if wallTries % 2 == 1 then
        for i = 1, #panels do
            local q = panels[i]
            if q.visible and q.enabled then
                for j = 1, #q.list do
                    local w = q.list[j]
                    if w.kind == "Button" and not w.hidden and w.enabled and w.c.name == "showGoal" and widgetRect(w) then
                        local o = widgetRect(w)
                        return math.floor((o.left + o.right) / 2), math.floor((o.top + o.bottom) / 2), "the goal panel, a place as large as the screen being in front"
                    end
                end
            end
        end
    end
    return 400, 300, "a place as large as the screen, in front"
end
-- (The test aid's step for the button in front: true and the place when it, or the goal panel for it, is to be
-- pressed.)
function KrolBoot.aidFrontButton(front, all, paired)
    -- Where several such buttons are as near as each other (a set of keys to be pressed in some order), the
    -- order is learned by trying: one place of the order at a time, each key in turn, and what is known so far
    -- pressed again from the start after a wrong one (the game begins the order again at a wrong key). A key
    -- is known to be right when the game has marked one thing more as so than with the keys before it. (A player
    -- has the order from a clue in the room, a picture, which the aid cannot read; the game's own marks of
    -- how far the order has got, which the player does not see, stand in for it. Nothing of the order is
    -- written here: it is found afresh each time.)
    local keys = {}
    for _, c in ipairs(all) do
        if c.z == front.z and not paired[c.rec] and type(c.r.cursor) == "table" and c.r.cursor.name == "Manipulate" then keys[#keys + 1] = c end
    end
    -- (Only keys that are shapes of one picture are learned so: such a set stays the same from press to press.
    -- Other sets, which change as they are pressed, are pressed in the order the scene made them, one after
    -- another and round again.)
    if #keys > 1 and not (type(keys[1].r.ref) == "string" and keys[1].r.ref ~= "") then
        table.sort(keys, function(a, b) return a.made < b.made end)
        if keyScene ~= mainStream.scene then keyScene, keyLast = mainStream.scene, 0 end
        local pick = keys[1]
        for _, c in ipairs(keys) do
            if c.made > keyLast then pick = c break end
        end
        keyLast = pick.made
        return true, pick.sx, pick.sy, "key " .. tostring(pick.made % 1e5) .. " of " .. #keys
    end
    if #keys > 1 then
        -- (Told apart by where they are: the game makes a key anew each time it is pressed.)
        table.sort(keys, function(a, b)
            if a.x ~= b.x then return a.x < b.x end
            return a.y < b.y
        end)
        if keyScene ~= mainStream.scene then
            keyScene, keyKnown, keyAt, keyTry, keyWas, keyWarm, keyBase = mainStream.scene, {}, 0, 1, nil, 0, nil
        end
        -- (How much the game has marked true, the keys' own marks left out.)
        local own, marked = {}, 0
        for _, c in ipairs(keys) do
            if type(c.r.flags) == "table" then
                for name in pairs(c.r.flags) do own[name] = true end
            end
        end
        for name, value in pairs(Flags) do
            if value == true and not own[name] then marked = marked + 1 end
        end
        -- (Every key is pressed twice round first: a key marks things of its own the first time it is
        -- pressed, and the least ever marked after that is the count with nothing of the order done.)
        local pick, what
        if keyWarm < 2 * #keys then
            keyWarm = keyWarm + 1
            if keyWarm > #keys then keyBase = math.min(keyBase or marked, marked) end
            pick, what = keys[(keyWarm - 1) % #keys + 1], "a first round"
        else
            keyBase = math.min(keyBase or marked, marked)
            local far = marked - keyBase
            if keyWas then
                if far == #keyKnown + 1 then
                    keyKnown[#keyKnown + 1] = keyTry
                    keyAt, keyTry = #keyKnown, 1
                else
                    keyAt, keyTry = 0, keyTry % #keys + 1
                end
                keyWas = nil
            elseif far ~= keyAt then
                keyAt = 0  -- (not where it was thought to be: from the start again)
            end
            if keyAt < #keyKnown then
                keyAt = keyAt + 1
                pick, what = keys[keyKnown[keyAt]] or keys[1], "known place " .. keyAt
            else
                pick, what, keyWas = keys[keyTry] or keys[1], "trying place " .. (#keyKnown + 1), true
            end
        end
        return true, pick.sx, pick.sy, "key " .. tostring(pick.made % 1e5) .. " of " .. #keys .. " (" .. what .. ")"
    end
    -- (A button pressed three times running to no effect: a box of the game's may be waiting for its goal
    -- panel to be clicked, as one of its hints asks, so that is clicked once before the button is tried again.)
    -- (Counted by where the button is, in which scene: a puzzle may make its button anew at each press.)
    local frontNow = tostring(mainStream.scene) .. ":" .. front.x .. "," .. front.y
    if frontRec == frontNow then frontTries = frontTries + 1 else frontRec, frontTries = frontNow, 1 end
    if frontTries == 4 then
        for i = 1, #panels do
            local q = panels[i]
            if q.visible and q.enabled then
                for j = 1, #q.list do
                    local w = q.list[j]
                    if w.kind == "Button" and not w.hidden and w.enabled and w.c.name == "showGoal" and widgetRect(w) then
                        local o = widgetRect(w)
                        return true, math.floor((o.left + o.right) / 2), math.floor((o.top + o.bottom) / 2), "the goal panel, a button in front having done nothing"
                    end
                end
            end
        end
    end
    -- (After that it is left alone but for one press in twelve, and the rules below have their turn: a
    -- puzzle's "next" button does nothing until the puzzle's page is done.)
    if frontTries <= 4 or frontTries % 12 == 0 then return true, front.sx, front.sy, "button in front" end
end
-- (The test aid's step for a button on a box: true and the place when one is to be pressed.)
function KrolBoot.aidBoxButton(all, paired)
    -- Or a button on a box: a thing that takes clicks lying inside a much larger one that is no nearer. Where
    -- there are several (those with the pressing pointer, if any have it), they are pressed in the order the scene
    -- made them, one after another and round again, as a set of keys is.
    local onBox, pressing = {}, false
    -- (The box may be a place already clicked and so done: a click meant for something else can land on it.)
    local boxes = {}
    for _, c in ipairs(clickables(true)) do
        if c.x >= 0 and c.x < 800 and c.y >= 0 and c.y < 600 then boxes[#boxes + 1] = c end
    end
    for _, c in ipairs(all) do
        if not paired[c.rec] then
            for _, box in ipairs(boxes) do
                if box ~= c and not paired[box.rec] and box.z <= c.z and box.wide * box.tall >= 4 * c.wide * c.tall
                   and math.abs(c.x - box.x) <= (box.wide - c.wide) / 2 and math.abs(c.y - box.y) <= (box.tall - c.tall) / 2 then
                    onBox[#onBox + 1] = c
                    if type(c.r.cursor) == "table" and c.r.cursor.name == "Manipulate" then pressing = true end
                    break
                end
            end
        end
    end
    if pressing then
        local only = {}
        for _, c in ipairs(onBox) do
            if type(c.r.cursor) == "table" and c.r.cursor.name == "Manipulate" then only[#only + 1] = c end
        end
        onBox = only
    end
    if #onBox > 0 then
        table.sort(onBox, function(a, b) return a.made < b.made end)
        if keyScene ~= mainStream.scene then keyScene, keyLast = mainStream.scene, 0 end
        local pick = onBox[1]
        if pressing then
            -- (Round after round, each in the next of the orders the buttons can be pressed in: a box of this
            -- kind opens to one order only, and the game shows which by marks the aid cannot read.)
            if boxScene ~= mainStream.scene or boxCount ~= #onBox then boxScene, boxCount, boxPresses = mainStream.scene, #onBox, 0 end
            local round, place = math.floor(boxPresses / #onBox), boxPresses % #onBox
            boxPresses = boxPresses + 1
            local left = {}
            for i = 1, #onBox do left[i] = onBox[i] end
            local total = 1
            for i = 2, #left do total = total * i end
            local index = round % total
            for at = 0, place do
                total = total / (#left)
                local k = math.floor(index / total)
                index = index % total
                pick = table.remove(left, k + 1)
                if at == place then break end
            end
        end
        return true, pick.sx, pick.sy, "button on a box"
    end
end
-- (The test aid's step for the game held behind a screen of the interface's: true and the place of its one button.)
function KrolBoot.aidHeldScreenButton()
    -- Or, with the game held behind a screen of the interface's (the journal), that screen's one button.
    if mainStream.held then
        local only, count = nil, 0
        for i = 1, #panels do
            local q = panels[i]
            if q.visible and q.enabled then
                for j = 1, #q.list do
                    local w = q.list[j]
                    if w.kind == "Button" and not w.hidden and w.enabled and widgetRect(w) then only, count = w, count + 1 end
                end
            end
        end
        if count == 1 then
            local o = widgetRect(only)
            return true, math.floor((o.left + o.right) / 2), math.floor((o.top + o.bottom) / 2), "the interface's one button (" .. tostring(only.c.name) .. ")"
        end
    end
end
-- (The test aid's step for the way on: true and the place when there is one to take.)
function KrolBoot.aidWayOn(match)
    -- Nothing left to pair: the nearest thing on the screen that takes clicks and is not one of the paired
    -- things is taken for the way on.
    local navs = {}
    if type(match.allBadges) == "table" then
        for _, badge in pairs(match.allBadges) do
            local ok, nav = pcall(function() return badge.nav end)
            if ok and nav ~= nil then navs[nav] = true end
        end
    end
    -- (If the first does not lead away, the next is tried the next time, and so on round.)
    local ways = {}
    for _, c in ipairs(clickables()) do
        if not navs[c.rec] and c.x >= 0 and c.x < 800 and c.y >= 0 and c.y < 600 then ways[#ways + 1] = c end
    end
    if #ways > 0 then
        if wayScene ~= mainStream.scene then wayScene, wayTries = mainStream.scene, 0 end
        local c = ways[wayTries % #ways + 1]
        wayTries = wayTries + 1
        return true, c.sx, c.sy, "the way on (" .. ((wayTries - 1) % #ways + 1) .. " of " .. #ways .. ")"
    end
end
-- (The test aid's place to click for the pairing of the scene's matching: the pair to make, or what to do with none
-- ready.)
function KrolBoot.aidPairing(env, match, sc2scr)
    local names = {}
    local known = rawget(env, "badge_table")
    if type(known) == "table" then
        for name, badge in pairs(known) do names[badge] = name end
    end
    -- (A tool, one of the things carried along the foot of the screen, is paired as a thing in the room is, and
    -- is clicked where it sits in the interface.)
    local function tool(badge)
        -- (The first Dossier game names the tool's item `flag`, the second `inventory`.)
        local ok2, item = pcall(function() return badge.flag or badge.inventory end)
        if not ok2 or type(item) ~= "string" then return nil end
        for i = 1, #panels do
            local q = panels[i]
            if q.visible then
                for j = 1, #q.list do
                    local w = q.list[j]
                    if w.item and string.upper(w.item) == string.upper(item) and not w.hidden then return w end
                end
            end
        end
        return nil
    end
    local function live(badge)
        if tool(badge) then return true end
        -- (A tool whose item the player does not hold has no button to click: not to be paired yet.)
        local okt, item = pcall(function() return badge.flag or badge.inventory end)
        if okt and type(item) == "string" then return false end
        local ok, nav = pcall(function() return badge.nav end)
        if not ok or nav == nil then return false end
        local ok2, on = pcall(function() return nav.active end)
        return ok2 and on and true or false
    end
    local function place(badge)
        local w = tool(badge)
        if w then
            local o = widgetRect(w)
            return math.floor((o.left + o.right) / 2), math.floor((o.top + o.bottom) / 2)  -- already screen coords
        end
        local nav = badge.nav
        local o = nav.onScreen
        local x, y = (o.left + o.right) / 2, (o.top + o.bottom) / 2
        local m = krol.backing(nav).transform
        if getmetatable(m) == Matrix then x, y = x * m.a + y * m.c + m.tx, x * m.b + y * m.d + m.ty end
        return sc2scr(math.floor(x), math.floor(y))
    end
    local function opened(badge)
        if tool(badge) then return true end
        if type(match.openList) ~= "table" then return false end
        for _, open in pairs(match.openList) do
            if type(open) == "table" and open.badge == badge then return true end
        end
        return false
    end
    local waiting = {}
    local chosen, second, urgent, putDown = nil, nil, false, false
    local function state(badge)
        if not badge then return "none" end
        if not live(badge) then
            local items = {}
            for i = 1, #panels do
                for j = 1, #panels[i].list do
                    local w = panels[i].list[j]
                    if w.item then items[#items + 1] = tostring(w.item) .. (w.hidden and "(h)" or "") .. (panels[i].visible and "" or "(pv)") end
                end
            end
            local ok, nav = pcall(function() return badge.nav end)
            local ok2, flag = pcall(function() return badge.flag end)
            local ok3, inv = pcall(function() return badge.inv end)
            return "<nav=" .. tostring(ok and nav) .. " flag=" .. tostring(ok2 and flag) .. " inv=" .. tostring(ok3 and inv) .. " items=" .. table.concat(items, ",") .. ">"
        end
        return (live(badge) and "L" or "") .. (opened(badge) and "O" or "") .. (badge.selected and "S" or "")
    end
    -- (A thing that is in several pairs not yet made is part of a code: a safe that takes three numbers in one
    -- order. Such pairs are never left alone as turned down, and once the shared thing is picked the other is
    -- chosen among them by chance, so that every order comes up.)
    local inPairs, codeChoices = {}, {}
    local function count(list)
        if type(list) ~= "table" then return end
        for pair, link in pairs(list) do
            if type(pair) == "table" and type(link) == "table" and not (link.flag and Flags[link.flag]) then
                for k = 1, 2 do
                    if pair[k] then inPairs[pair[k]] = (inPairs[pair[k]] or 0) + 1 end
                end
            end
        end
    end
    count(match.sets)
    do
        local ok, list = pcall(function() return match.linkQueue.queue end)
        if ok then count(list) end
    end
    local function look(list, queued)
        if type(list) ~= "table" then return end
        for pair, link in pairs(list) do
            if type(pair) == "table" and type(link) == "table" and not (link.flag and Flags[link.flag]) then
                local a, b = pair[1], pair[2]
                local label = tostring(names[a] or "?") .. "+" .. tostring(names[b] or "?") .. (link.flag and (" (" .. tostring(link.flag) .. ")") or "")
                local taken = false
                -- (A pair the game has turned down four times is left alone for a while, so that other pairs and
                -- things not yet opened get their turn; what it waits on may be one of those. A thing of it still
                -- picked is clicked again first, which puts it down.)
                -- (A tool is in many pairs by its nature and makes no code.)
                local code = a and b and (((inPairs[a] or 0) > 1 and not tool(a)) or ((inPairs[b] or 0) > 1 and not tool(b)))
                local refused = not code and (autoTries[label] or 0) >= 4
                -- (A pair with no flag of its own can be made again and again, and says nothing new: twice is enough.)
                local spent = not link.flag and (autoMade[tostring(mainStream.scene) .. label] or 0) >= 2
                if refused and a and b then
                    autoRests[label] = (autoRests[label] or 0) + 1
                    if autoRests[label] > 12 then autoRests[label], autoTries[label], refused = nil, 2, false end
                end
                if spent then
                    taken = true
                elseif refused and a and b then
                    local held = a.selected and a or b.selected and b or nil
                    if held and live(held) and not tool(held) and not urgent then chosen, second, urgent, putDown = held, label, true, true end
                elseif a and b then
                    if (a.selected and live(b)) or (b.selected and live(a)) then
                        -- (One of the pair is picked and the other can be: that comes before anything else.)
                        if code then codeChoices[#codeChoices + 1] = { a.selected and b or a, label } end
                        if not urgent then chosen, second, urgent = a.selected and b or a, label, true end
                        taken = true
                    elseif not a.selected and not b.selected and (live(a) or live(b)) and (live(a) or opened(a)) and (live(b) or opened(b)) then
                        -- (The thing in the room first, then the tool.)
                        -- (Among pairs tried equally often the choice is by chance: some sets of pairs are a code, to
                        -- be made in one order, and the same wrong order would otherwise be tried for ever.)
                        local fewer = (autoTries[label] or 0) < (autoTries[second] or 0)
                        local level = (autoTries[label] or 0) == (autoTries[second] or 0) and autoChance(2) == 1
                        if not urgent and (not chosen or fewer or level) then
                            local first = live(a) and a or b
                            if tool(first) and first == a and live(b) and not tool(b) then first = b end
                            chosen, second = first, label
                        end
                        taken = true
                    end
                end
                if not taken then waiting[#waiting + 1] = label .. ":" .. (queued and "q " or "") .. state(a) .. "/" .. state(b) end
            end
        end
    end
    look(match.sets, false)
    local queue = match.linkQueue
    if queue ~= nil then
        local ok, list = pcall(function() return queue.queue end)
        if ok then look(list, true) end
    end
    table.sort(waiting)
    -- With no pair to make, a thing that can be clicked and has not been opened yet is opened: the game may be
    -- waiting for it to be found.
    if not chosen and type(match.allBadges) == "table" then
        for _, badge in pairs(match.allBadges) do
            if not tool(badge) and live(badge) and not opened(badge) and not badge.selected then
                local x, y = place(badge)
                if x >= 0 and x < 800 and y >= 0 and y < 530 then return x, y, "a thing not yet opened (" .. tostring(names[badge] or "?") .. ")" end
            end
        end
    end
    -- (Also when pairs are left that cannot be made yet: what they wait on may be in another room.)
    if not chosen then
        local done, wx, wy, wwhat = KrolBoot.aidWayOn(match)
        if done then return wx, wy, wwhat end
    end
    if not chosen then return nil, nil, "no pair ready; waiting: " .. table.concat(waiting, "; ") .. " | " .. krol_debug_clickables() end
    if urgent and not putDown and #codeChoices > 1 then
        local pick = codeChoices[autoChance(#codeChoices)]
        chosen, second = pick[1], pick[2]
    end
    if urgent and not putDown then
        autoTries[second] = (autoTries[second] or 0) + 1
        local key = tostring(mainStream.scene) .. second
        autoMade[key] = (autoMade[key] or 0) + 1
    end
    local x, y = place(chosen)
    return x, y, "pair " .. second .. ": " .. tostring(names[chosen] or "?")
end
-- A test aid: where to click next to get on with a room of things to be paired, or nothing if no pair is ready.
-- It reads the game's own matching script's lists: a pair is ready when its flag is not yet set and both of its
-- things can be clicked. One of the pair already picked, the other is the place; otherwise the first. A pair
-- the script still holds back is one whose things have not both been opened by a click: the unopened one is
-- the place. Also answers with a line saying what it chose, or what stands in the way.
function krol_debug_auto()
    -- (krollua passes these scene coords to game.pointer(), which inView then transforms back with sceneView.
    -- Returning screen coords (sceneView.x + sceneX * sceneView.s) gives the correct round-trip for games 20 to 25, 01R
    -- and D02.
    -- For older games sceneView == plainView so this is an identity. Panel-button returns use widgetRect, which
    -- is already in screen space, and are left untransformed.)
    -- (No point, as a puzzle's step answers when it has nothing to press: none.)
    local function sc2scr(x, y)
        if x == nil or y == nil then return nil, nil end
        return math.floor(sceneView.x + x * sceneView.s), math.floor(sceneView.y + y * sceneView.s)
    end
    local env = mainStream.globals
    local match = env and rawget(env, "ClickPoint")
    -- (A scene that keeps its matching under another name: the record that answers to the matching's messages.)
    if match == nil then
        for i = 1, #mainStream.records do
            if krol.backing(mainStream.records[i]).messagingName == "BadgeMatch" then match = mainStream.records[i] end
        end
    end
    local done, rx, ry, rwhat = KrolBoot.aidReply(sc2scr)
    if done then return rx, ry, rwhat end
    local smoothie = nil
    for i = 1, #mainStream.records do
        local r = krol.backing(mainStream.records[i])
        if r.krolActive and type(r.buttons) == "table" and type(r.cups) == "table" and type(r.recipe) == "table" then smoothie = r end
    end
    local data = nil
    for i = 1, #mainStream.records do
        local r = krol.backing(mainStream.records[i])
        if r.krolActive and not r.done and r.won == nil and r.OnMouseMove and r.gameGrid ~= nil and r.activeGrid ~= nil and r.nextGrid ~= nil then data = r end
    end
    local bombs = nil
    for i = 1, #mainStream.records do
        local r = krol.backing(mainStream.records[i])
        if r.krolActive and r.playArea ~= nil then
            local ok, area = pcall(krol.backing, r.playArea)
            -- (In the duel there are two boards: the player's is the one on the left.)
            if ok and type(area) == "table" and area.grid ~= nil and area.cursorBomb ~= nil and area.cursorArea ~= nil
               and (bombs == nil or area.cursorArea.left < bombs.cursorArea.left) then bombs = area end
        end
    end
    local lock = nil
    for i = 1, #mainStream.records do
        local r = krol.backing(mainStream.records[i])
        -- (Not once it has said it is done, or says whether it was won: what comes up then is for the other rules.)
        if r.krolActive and not r.done and r.won == nil and r.OnMouseMove and r.gameGrid ~= nil and r.goalGrid ~= nil and r.activeDis ~= nil then lock = r end
    end
    -- A button in front of everything (a box of words to be read and sent away) comes first: the nearest thing
    -- that takes clicks, if it shows the hand and is not one of the things to be paired.
    local paired = {}
    if (type(match) == "table" or type(match) == "userdata") and type(match.allBadges) == "table" then
        for _, badge in pairs(match.allBadges) do
            local ok, nav = pcall(function() return badge.nav end)
            if ok and nav ~= nil then paired[nav] = true end
        end
    end
    local done, gx, gy, gwhat = KrolBoot.aidGoalPanelClose()
    if done then return gx, gy, gwhat end
    -- (Only what is on the screen is looked at for buttons: a wide room has things beyond its edges.)
    local all = {}
    for _, c in ipairs(clickables()) do
        if c.x >= 0 and c.x < 800 and c.y >= 0 and c.y < 600 then all[#all + 1] = c end
    end
    local front = all[1]
    -- A place as large as the screen in front of everything takes every click: a hint of the game's that waits
    -- for its goal panel to be clicked lies so. The goal panel is clicked, and every other time the place itself
    -- (it may be one that only wants a click anywhere).
    if front and front.wide >= 800 and front.tall >= 600 then
        return KrolBoot.aidScreenWidePlace(front)
    end
    if front and not paired[front.rec] and type(front.r.cursor) == "table" and front.r.cursor.name == "Manipulate" then
        local done, fx, fy, fwhat = KrolBoot.aidFrontButton(front, all, paired)
        if done then return fx, fy, fwhat end
    end
    -- Or a button that shows the menu's pointer (the choices of a box that asks something): the leftmost.
    local choice = nil
    for _, c in ipairs(all) do
        if not paired[c.rec] and type(c.r.cursor) == "table" and c.r.cursor.name == "Menu" and (choice == nil or c.x < choice.x) then choice = c end
    end
    local choices = 0
    for _, c in ipairs(all) do
        if not paired[c.rec] and type(c.r.cursor) == "table" and c.r.cursor.name == "Menu" then choices = choices + 1 end
    end
    -- (One alone counts too, if it is in the picture and not in the strip under it: the "okay" of a game lost.)
    if choice and (choices >= 2 or choice.y < 530) then return choice.sx, choice.sy, "the first choice of a box" end
    local done, bx, by, bwhat = KrolBoot.aidBoxButton(all, paired)
    if done then return bx, by, bwhat end
    if smoothie and not (smoothie.iWon or smoothie.lost) then
        local ok, mx, my, what = pcall(KrolBoot.aidSmoothieMove, smoothie)
        if not ok then return nil, nil, "smoothie: could not be read: " .. tostring(mx) end
        local sx, sy = sc2scr(mx, my); return sx, sy, what
    end
    if bombs and not (bombs.done or bombs.freeze) then
        local ok, mx, my, what = pcall(KrolBoot.aidBombsMove, bombs)
        if not ok then return nil, nil, "bombs: could not be read: " .. tostring(mx) end
        local sx, sy = sc2scr(mx, my); return sx, sy, what
    end
    if data then
        local ok, mx, my, what = pcall(KrolBoot.aidDataMove, data)
        if not ok then return nil, nil, "data: could not be read: " .. tostring(mx) end
        local sx, sy = sc2scr(mx, my); return sx, sy, what
    end
    if lock then
        local ok, mx, my, what = pcall(KrolBoot.aidLockMove, lock)
        if not ok then return nil, nil, "lock: could not be read: " .. tostring(mx) end
        local sx, sy = sc2scr(mx, my); return sx, sy, what
    end
    local done, hx, hy, hwhat = KrolBoot.aidHeldScreenButton()
    if done then return hx, hy, hwhat end
    for i = 1, #mainStream.records do
        local r = krol.backing(mainStream.records[i])
        if r.OnMouseMove and r.gameGrid ~= nil then
            -- (A game lost offers one choice, to try again.)
            if choice then return choice.sx, choice.sy, "the choice of a game that is over" end
            return nil, nil, "lock over: active=" .. tostring(r.krolActive) .. " done=" .. tostring(r.done) .. " won=" .. tostring(r.won) .. " pause=" .. tostring(r.externalPause) .. " | " .. krol_debug_clickables()
        end
    end
    if type(match) ~= "table" and type(match) ~= "userdata" then return nil, nil, "no matching in this scene | " .. krol_debug_clickables() end
    return KrolBoot.aidPairing(env, match, sc2scr)
end

-- (A test aid: the modern bar's buttons as "what:id", in its order.)
function krol_debug_modern_bar()
    local out = {}
    for _, e in ipairs((barButtons())) do out[#out + 1] = e.what .. ":" .. e.id end
    return table.concat(out, " ")
end
