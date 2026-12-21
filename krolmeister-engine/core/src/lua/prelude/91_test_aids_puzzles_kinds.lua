-- Part of the Krolmeister Project (2019-2026).
-- ── test aids: the general puzzle test, the solvers of kinds ──────────────
-- The registry of solvers for the kinds the search does not solve: A.solvers by the kind's maker, A.shapes by what
-- the puzzle's table holds. Each is played as the search is (see A.press and the rest in the first part).
PuzzleAid = PuzzleAid or {}
;(function()
local A = PuzzleAid
local backing, field = A.backing, A.field
-- ── the solvers, by maker ──
local S = A.solvers

-- Tumblers stepped to a solution's order (MakeTumblerPuzzle): the script compares each tumbler's state with the
-- order of a solution that ends the puzzle; each tumbler's up arrow is pressed until its state is that order's.
-- (Of a script's answers, the one that counts now: its `active` test passes, if it has one; one named "won" or ending
-- the puzzle first.)
local function live(sol)
    if type(sol) ~= "table" then return false end
    local a = sol.active
    if type(a) == "function" then
        local ok, yes = pcall(a, sol)
        return ok and yes and true or false
    end
    return a ~= false
end
function A.pick(solutions)
    if type(solutions) ~= "table" then return nil end
    if live(solutions.won) then return solutions.won, "won" end
    for name, sol in pairs(solutions) do
        if live(sol) and (sol.endsPuzzle or sol.endPuzzle) then return sol, name end
    end
    for name, sol in pairs(solutions) do if live(sol) then return sol, name end end
    return nil
end

S.MakeTumblerPuzzle = function(c)
    local input, p = c.input, backing(c.made)
    local sol = A.pick(input.solutions)
    local order = sol and sol.order
    if not order then return "stuck no solution order in the script's table" end
    for i, want in ipairs(order) do
        local t = p.tumblers[i]
        local guard = 0
        while t.state ~= want and guard < 40 do
            A.press(t.upArrow.hotspot, "tumbler " .. i)
            A.wait(400)
            guard = guard + 1
        end
    end
end

-- Buttons pressed in the order of the script's solution (MakeHorusPuzzle and its like): the script compares the
-- presses kept with its solution, button by button.
local function pressInOrder(c)
    local p = backing(c.made)
    local solution = p.solution or c.input.solution
    if type(solution) ~= "table" then return "stuck no solution in the script's table" end
    for _, i in ipairs(solution) do
        local b = p.Buttons and p.Buttons[i] or p.buttons and p.buttons[i]
        if not b then return "stuck no button " .. tostring(i) end
        A.press(b.hotspot or b, "button " .. tostring(i))
        A.wait(500)
    end
end
S.MakeHorusPuzzle = pressInOrder

-- Keys pressed in the order of one of the script's answers (MakeComboLockPuzzle): the script keeps each key's place
-- in its table of keys as it is let go, and looks for an answer among the last presses; the junior or senior answers
-- are the ones its own test chose. A key's place on the screen is the one the script gave it.
-- (Its puzzle is done only by a win: the script calls Done once an answer is found.)
A.wins.MakeComboLockPuzzle = function(c) return field(c.made, "done") == true, "puzzle done by its answer" end
A.wins.MakeKeyInPuzzle = function(c) return field(c.made, "done") == true, "puzzle done by its key" end
S.MakeComboLockPuzzle = function(c)
    local p, input = backing(c.made), c.input
    if type(p.answers) ~= "table" then return A.shapes[1].solve(c) end
    local answers = p.answers
    if type(answers) ~= "table" or type(answers[1]) ~= "table" then return "stuck no answers in the puzzle's table" end
    for _, id in ipairs(answers[1]) do
        local k = input.keys[id]
        if not k then return "stuck the answer names no key " .. tostring(id) end
        local place = k.onScreenHS or k.onScreen
        local key
        for _, made in ipairs(p.keys) do if made.onScreen == place then key = made end end
        if not key then return "stuck no key made for " .. tostring(id) end
        A.press(key.hotspot, "key " .. tostring(id))
        A.wait((input.keyDuration or 0.2) * 1000 + 300)
    end
end

-- A word typed and given with Enter (MakePassword, MakePasswordPuzzle): the script compares the text typed, in
-- capitals, with each of its answers (an answer's text in the game's texts where it says so).
local function answerText(input)
    local sols = input.solutions or input.solution or input.password or input.answers or input.answer
    if type(sols) == "string" then return sols end
    if type(sols) ~= "table" then return nil end
    -- (A list of answers each a table holding its text, the one the script counts now first: its `active` not false.)
    local fallback
    for _, v in ipairs(sols) do
        if type(v) == "table" then
            local text = v.password or v.answer or v.solution or v.word or v.text or v.code
            if type(text) == "string" then
                if v.active ~= false then return text end
                fallback = fallback or text
            end
        end
    end
    if fallback then return fallback end
    for k, v in pairs(sols) do
        -- (An answer kept as a key, its value whether it is a name of the game's texts.)
        if type(k) == "string" and type(v) == "boolean" then
            if v == true and type(Autotext) == "table" and Autotext[k] then return tostring(Autotext[k]) end
            return k
        end
        if type(v) == "string" then return v end
    end
    return nil
end
A.answerText = answerText
-- (The interface's text boxes now shown, in the panels' order: each one's middle on the screen.)
function A.editBoxes()
    local out = {}
    if not (A.panelList and A.widgetRect and A.panelView) then return out end
    for _, q in ipairs(A.panelList()) do
        if q.visible and q.enabled then
            for _, w in ipairs(q.list) do
                if w.kind == "EditBox" and not w.hidden and w.enabled then
                    local o = A.widgetRect(w)
                    if o then
                        local v = A.panelView(q)
                        out[#out + 1] = { v.x + (o.left + o.right) / 2 * v.s, v.y + (o.top + o.bottom) / 2 * v.s }
                    end
                end
            end
        end
    end
    return out
end
local function typed(c)
    local text = answerText(c.input)
    if not text then return "stuck no answer text in the script's table" end
    A.wait(500)
    -- (Several boxes, each to hold one of the answers: each is clicked and given its own.)
    local boxes = A.editBoxes()
    if type(c.input.boxes) == "table" and #boxes > 1 and type(c.input.solutions) == "table" then
        for i, at in ipairs(boxes) do
            coroutine.yield(string.format("click %d %d", at[1], at[2]))
            A.wait(200)
            A.type(tostring(c.input.solutions[i] or c.input.solutions[1]))
            A.wait(200)
        end
        A.type("\n")
        A.wait(500)
        A.pressCheck(c.input)
        return
    end
    if #boxes == 1 then
        coroutine.yield(string.format("click %d %d", boxes[1][1], boxes[1][2]))
        A.wait(200)
    end
    A.type(text)
    A.wait(300)
    A.type("\n")
    A.wait(500)
    A.pressCheck(c.input)
end
-- (The script's own button that has the answer checked, where its table has one: pressed once the text is in.)
function A.pressCheck(input)
    for _, f in ipairs({ "check", "okButton", "okayButton", "ok", "submit", "enterButton", "enter" }) do
        local b = input[f]
        if (type(b) == "table" or type(b) == "userdata") and field(b, "onScreen") then
            if type(b) == "userdata" then A.press(b, f) else A.pressRect(b.onScreen, f) end
            A.wait(800)
            return
        end
    end
    A.wait(500)
end
S.MakePassword = typed
-- (Game 25's maker of that name is a board of labeled lights, not a typed word: see lightsCoveringLabels.)
S.MakePasswordPuzzle = function(c)
    if type(c.input.buttons) == "table" and type(c.input.buttons[1]) == "table" and c.input.buttons[1][1] then
        return A.lightsCoveringLabels(c)
    end
    return typed(c)
end

-- A square of labeled lights (game 25's computer lock): the script asks for as many lights on as there are columns,
-- no two in one row or one column, whose labels together hold every number from 1 to that count. Such a choice is
-- searched for, column by column, and those lights pressed.
function A.lightsCoveringLabels(c)
    local cols = c.input.buttons
    local n = #cols
    local pick, used = {}, {}
    local function covers()
        local key = ""
        for x = 1, n do key = key .. tostring(cols[x][pick[x]].label) end
        for id = 1, n do if not key:find(tostring(id), 1, true) then return false end end
        return true
    end
    local function go(x)
        if x > n then return covers() end
        for y = 1, #cols[x] do
            if not used[y] then
                used[y], pick[x] = true, y
                if go(x + 1) then return true end
                used[y] = false
            end
        end
        return false
    end
    if not go(1) then return "stuck no choice of lights meets the script's test" end
    local p = backing(c.made)
    for x = 1, n do
        A.press(p.buttons[x][pick[x]].hotspot, "light " .. x)
        A.wait(400)
    end
end
A.wins.MakePasswordPuzzle = function(c) return field(c.made, "win") == true, "puzzle.win" end

-- A sudoku of tiles (MakeSudokuPuzzle, game 20's form: bins of the nine kinds, a grid of 81 places, the given rows as
-- text): the script's test is that every row, column and box holds each kind once. The grid is solved from the given
-- tiles, then each open place is given its kind: the kind's bin clicked, then the place.
function A.sudoku(grid)
    local function ok(r, col, v)
        for i = 1, 9 do
            if grid[r][i] == v or grid[i][col] == v then return false end
        end
        local br, bc = math.floor((r - 1) / 3) * 3, math.floor((col - 1) / 3) * 3
        for i = 1, 3 do for j = 1, 3 do if grid[br + i][bc + j] == v then return false end end end
        return true
    end
    local function go()
        for r = 1, 9 do
            for col = 1, 9 do
                if grid[r][col] == 0 then
                    for v = 1, 9 do
                        if ok(r, col, v) then
                            grid[r][col] = v
                            if go() then return true end
                            grid[r][col] = 0
                        end
                    end
                    return false
                end
            end
        end
        return true
    end
    return go() and grid or nil
end
S.MakeSudokuPuzzle = function(c)
    local p, input = backing(c.made), c.input
    if not (input.grid and input.grid.initial and p.slots and p.bins) then return "stuck the table is not of the tile sudoku's shape" end
    local grid = {}
    for r = 1, 9 do
        grid[r] = {}
        for col = 1, 9 do grid[r][col] = tonumber(string.sub(input.grid.initial[r], col, col)) or 0 end
    end
    if not A.sudoku(grid) then return "stuck the given tiles have no solution" end
    for _, slot in ipairs(p.slots) do
        local want = grid[slot.row][slot.column]
        if not slot.fixed and slot.type ~= want then
            A.press(p.bins[want].hotspot, "bin " .. want)
            A.wait(250)
            A.press(slot.hotspot, "place " .. slot.row .. "," .. slot.column)
            A.wait(250)
        end
    end
end

-- ── shapes: solvers for a kind by what its script's table holds, whatever its maker is named ──
-- Keys pressed in the order of the script's solution: the table names its solution as a list of keys (by name, by
-- the key's place in the table, or by its number), and its keys each with a rectangle on the screen. The script
-- compares the keys pressed, in order, with that list.
local function keyTable(input)
    for _, f in ipairs({ "keys", "buttons", "buttonInfo", "buttonList", "symbols" }) do
        if type(input[f]) == "table" then return input[f] end
    end
end
local function keyRect(k)
    if type(k) ~= "table" then return nil end
    return k.onScreenHS or k.hotspotOnScreen or k.onScreen or k.rect or k.buttonDest or k.dest
end
local function keyFor(keys, id)
    if keys[id] ~= nil then return keys[id] end
    for _, k in pairs(keys) do
        if type(k) == "table" and (k.name == id or k.id == id) then return k end
    end
end
local function orderedSolution(c)
    local input = c.input
    local sol = input.solution or input.order or input.sequence or input.answer
    if type(sol) ~= "table" and type(input.solutions) == "table" then
        local picked = A.pick(input.solutions)
        sol = picked and (picked.order or picked.answers and picked.answers[1] or picked.solution)
        if not sol and type(input.solutions[1]) == "table" then sol = input.solutions[1] end
    end
    if type(sol) ~= "table" or #sol == 0 then return nil end
    return sol
end
A.shapes[#A.shapes + 1] = {
    name = "keys in order",
    fits = function(c)
        local keys, sol = keyTable(c.input), orderedSolution(c)
        if not keys or not sol then return false end
        for _, id in ipairs(sol) do if not keyRect(keyFor(keys, id)) then return false end end
        return true
    end,
    solve = function(c)
        local keys, sol = keyTable(c.input), orderedSolution(c)
        for _, id in ipairs(sol) do
            A.pressRect(keyRect(keyFor(keys, id)), "key " .. tostring(id))
            A.wait(((c.input.keyDuration or c.input.pressDuration or 0.3) * 1000) + 400)
        end
        -- (And the table's enter button, where it has one, to have the keys checked.)
        local enter = c.input.enter or c.input.enterButton
        if type(enter) == "table" and keyRect(enter) then
            A.pressRect(keyRect(enter), "enter")
            A.wait(800)
        end
    end,
}

-- Codes keyed in and entered, step by step (a keypad): the table's solution is a list of codes, its buttons each name
-- the digit or sign it keys (`id`, `label`) with a rectangle, and an enter button has the code checked. The flags the
-- table names as needed for a solve (`canSolveFlags`) are the state of play it asks for, and are set.
local function codeButtons(input)
    local keys = input.buttons or input.keys
    if type(keys) ~= "table" then return nil end
    local byText = {}
    for _, b in pairs(keys) do
        if type(b) == "table" then
            local t = b.id or b.label or b.name
            local r = b.dest or b.onScreen or b.rect
            if t ~= nil and r then byText[tostring(t)] = r end
        end
    end
    return byText
end
A.shapes[#A.shapes + 1] = {
    name = "codes keyed in",
    fits = function(c)
        local input = c.input
        local sol = input.solution
        if type(sol) == "string" then sol = { sol } end
        local enter = input.enterButton
        if type(sol) ~= "table" or type(sol[1]) ~= "string" or type(enter) ~= "table" then return false end
        local by = codeButtons(input)
        if not by then return false end
        for _, code in ipairs(sol) do
            for ch in code:gmatch(".") do if not by[ch] then return false end end
        end
        return true
    end,
    solve = function(c)
        local input = c.input
        for _, f in ipairs(input.canSolveFlags or {}) do if type(f) == "string" then Flags[f] = true end end
        local sol = input.solution
        if type(sol) == "string" then sol = { sol } end
        local by = codeButtons(input)
        local enter = input.enterButton.dest or input.enterButton.onScreen
        for _, code in ipairs(sol) do
            for ch in code:gmatch(".") do
                A.pressRect(by[ch], "key " .. ch)
                A.wait(400)
            end
            A.pressRect(enter, "enter")
            A.wait(600)
        end
    end,
}

-- A word typed and given with Enter, for a puzzle that keeps the text typed (`enteredString`) and has its answers in
-- its table.
A.shapes[#A.shapes + 1] = {
    name = "typed answer",
    fits = function(c) return answerText(c.input) ~= nil and field(c.made, "enteredString") ~= nil end,
    solve = function(c) return A.solvers.MakePassword(c) end,
}

-- (The game run on until a test of its state passes, for at most so long.)
function A.until_(test, ms)
    local waited = 0
    while waited < (ms or 10000) do
        local ok, yes = pcall(test)
        if ok and yes then return true end
        A.wait(250)
        waited = waited + 250
    end
    return false
end

-- Memory pairs (MakeAMemory): each card the script deals keeps the number of its picture (`cardIdx`), wherever the
-- shuffle drawn at run time has put it; a pair is two cards of one number turned one after the other, and the script
-- counts the pairs found. Once the cards are dealt and may be turned, each pair's two cards are clicked in turn.
S.MakeAMemory = function(c)
    local p = backing(c.made)
    if not A.until_(function() return p.CanFlip and p.CanFlip() end, 20000) then return "stuck the cards never became ready to turn" end
    local byPicture, order = {}, {}
    for _, card in ipairs(p.slots or {}) do
        local idx = field(card, "cardIdx")
        if not byPicture[idx] then byPicture[idx] = {} order[#order + 1] = idx end
        table.insert(byPicture[idx], card)
    end
    for _, idx in ipairs(order) do
        local pair = byPicture[idx]
        for i = 1, #pair - 1, 2 do
            A.until_(function() return p.CanFlip() and p.firstCard == nil end, 8000)
            A.press(pair[i], "card " .. tostring(idx))
            A.until_(function() return p.firstCard ~= nil end, 3000)
            A.until_(function() return p.CanFlip() end, 3000)
            A.press(pair[i + 1], "its pair")
            A.wait(300)
        end
    end
end

-- A word keyed in on the keyboard and given with Enter (MakeKeyboardPuzzle): the script compares the letters keyed,
-- in any case, with its solution when Enter is keyed. Each letter goes as its key, going down and up.
S.MakeKeyboardPuzzle = function(c)
    local text = answerText(c.input)
    if not text then return "stuck no answer text in the script's table" end
    A.wait(500)
    for ch in text:upper():gmatch(".") do
        A.key(string.byte(ch))
        A.wait(100)
    end
    A.key(13)
    A.wait(800)
end

-- (A value a function of the running script holds as its own: one of its upvalues, by name.)
function A.upvalue(fn, name)
    if type(fn) ~= "function" then return nil end
    for i = 1, 200 do
        local n, v = debug.getupvalue(fn, i)
        if n == nil then return nil end
        if n == name then return v end
    end
end

-- The color-capture board game against the computer (MakeGridCapturePuzzle): no answer is fixed, so it is played by
-- the game's own scoring. On each of the player's turns the script has already worked out the move that captures the
-- most (`bestMove`, as it does for the computer); that tile is clicked. Played to the end of the game; the script
-- counts the player the winner on an equal or higher score.
S.MakeGridCapturePuzzle = function(c)
    local p = backing(c.made)
    local grid = A.upvalue(p.TakeTurn, "grid") or A.upvalue(p.ActivateNext, "grid")
    if not grid then return "stuck the board was not found in the script's state" end
    local turns = 0
    while not p.over and turns < 400 do
        if not A.until_(function() return p.over or (not p.curPlayer.ai and p.bestMove ~= nil) end, 15000) then break end
        if p.over then break end
        local data = grid:Retrieve(p.bestMove)
        if not data or not data.hs then return "stuck the best move has no place to click" end
        A.press(data.hs, "tile")
        A.wait(300)
        A.until_(function() return p.over or p.curPlayer.ai end, 3000)
        turns = turns + 1
    end
    A.until_(function() return p.win ~= nil end, 15000)
    if p.win ~= true then return "uncovered played by the game's own best move each turn, and the computer won" end
end

-- An item used on a place (MakeKeyInPuzzle): the script asks that the item held is its key when the place is
-- clicked. The key is taken in hand as the inventory gives it, then the place clicked.
S.MakeKeyInPuzzle = function(c)
    local input = c.input
    if not input.key or not input.hotzone then return "stuck no key or place in the script's table" end
    A.hold(input.key)
    A.wait(200)
    A.press(input.hotzone, "the place for " .. tostring(input.key))
    A.wait(500)
end
end)()
