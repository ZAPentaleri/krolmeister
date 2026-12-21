-- Part of the Krolmeister Project (2019-2026).
-- ── test aids: the general puzzle test, the solvers of game and arrangement kinds ──
-- One solver per kind, shared by every game and every puzzle of that kind: each knows its kind by what the puzzle's
-- own tables hold, reads the board and its state from them (and from the functions the puzzle's script keeps for its
-- own rules), works out its moves by those rules and plays them as the puzzle's own inputs. The script judges.
PuzzleAid = PuzzleAid or {}
;(function()
local A = PuzzleAid
local backing, field = A.backing, A.field

-- (The first table reached from a root (its fields, and the values its script functions hold) that passes a test.)
local function findTable(root, most, test)
    local found
    A.reach(root, most, function(x)
        if type(x) == "table" then
            local ok, yes = pcall(test, x)
            if ok and yes then found = x return true end
        end
    end)
    return found
end
A.findTable = findTable
-- (A value a function holds as its own, by name.)
local function upvalueOf(fn, name)
    if type(fn) ~= "function" then return nil end
    for i = 1, 255 do
        local n, v = debug.getupvalue(fn, i)
        if n == nil then return nil end
        if n == name then return v end
    end
end
A.upvalueOf = upvalueOf
-- (A record of the streams whose place is the shape of a picture named, for carrying points to the screen.)
local function recordWithRef(ref)
    for _, st in ipairs(A.streamList and A.streamList() or {}) do
        for _, rec in ipairs(st.records or {}) do
            local r = backing(rec)
            if type(r) == "table" and r.ref == ref then return rec, r end
        end
    end
end
A.recordWithRef = recordWithRef

-- (Whether a place is the nearest of those that take a click at its middle, none in front of it: a place covering
-- the scene while a line is spoken keeps the click from it.)
function A.onTop(rec)
    local b = backing(rec)
    local o = b and b.onScreen
    if not o or type(o.right) ~= "number" then return true end
    local list = A.clickables()
    local me
    for _, cl in ipairs(list) do if cl.r == b then me = cl end end
    if not me then return false end
    for _, cl in ipairs(list) do
        if cl == me then return true end
        if math.abs(cl.x - me.x) <= cl.wide / 2 and math.abs(cl.y - me.y) <= cl.tall / 2 then return false end
    end
    return true
end

-- (A place pressed once nothing in front of it keeps the click from it, waiting a while for that.)
function A.pressFree(rec, why, ms)
    A.until_(function() return A.onTop(rec) end, ms or 30000)
    return A.press(rec, why)
end

-- (A click on the middle of a rectangle once the nearest place taking a click there is the one of that rectangle,
-- waiting a while for that.)
function A.clickRect(o, ms)
    local x, y = (o.left + o.right) / 2, (o.top + o.bottom) / 2
    A.until_(function()
        for _, cl in ipairs(A.clickables()) do
            if math.abs(cl.x - x) <= cl.wide / 2 and math.abs(cl.y - y) <= cl.tall / 2 then
                return A.sameRect(cl.r.onScreen, o)
            end
        end
        return false
    end, ms or 30000)
    A.click(x, y)
end

-- ── pieces pushed onto a grid from its sides, groups of a kind taken away (a pushing match game) ──
-- The puzzle is a game actor whose rules are kept by a game state that answers IsValidMove, PushStagingAreaPiece,
-- UpdateBoard and GetTileInfo, with the board, the pieces waiting on each side and the next piece in the state's own
-- data, and its own rules for taking away a group (TileRemoval) and making a piece (GeneratePiece). Each turn every
-- push (each side, each row or column) is tried on the board by those rules and the board put back, looking one push
-- ahead with the piece that comes next; the push that leaves the fewest pieces, then the most pieces beside one of
-- their own kind, is played: the pointer on that side's tile, and a click. Won is the actor's state "Won".
local function pushGame(c)
    local gm, input = c.made, c.input
    if type(input) ~= "table" or type(input.stagingAreas) ~= "table" or type(input.grid) ~= "table" then return nil end
    local gs = findTable(gm, 6, function(t)
        return type(rawget(t, "IsValidMove")) == "function" and type(rawget(t, "PushStagingAreaPiece")) == "function"
            and type(rawget(t, "UpdateBoard")) == "function" and type(rawget(t, "GetTileInfo")) == "function"
    end)
    if not gs then return nil end
    local data = upvalueOf(gs.GetTileInfo, "data")
    local internal = upvalueOf(gs.IsValidMove, "internal")
    if type(data) ~= "table" or type(internal) ~= "table" or type(internal.TileRemoval) ~= "function" then return nil end
    return gm, input, gs, data, internal
end
local function actorState(a)
    local ok, s = pcall(function() return a.state end)
    return ok and s or nil
end
A.kinds[#A.kinds + 1] = {
    name = "pieces pushed onto a grid from its sides",
    fits = function(c) return pushGame(c) ~= nil end,
    won = function(c)
        if actorState(c.made) == "Won" then return true, "the game's actor won" end
        return false
    end,
    solve = function(c)
        local gm, input, gs, data, internal = pushGame(c)
        local env = getfenv(gs.IsValidMove)
        local MakeDirection = env.MakeDirection
        local size = input.grid.size
        local function board() return data.Board end
        local function pieces()
            local n, near = 0, 0
            local b = board()
            for y = 1, size.y do
                for x = 1, size.x do
                    local t = b:SafeRetrieve(Point:New(x, y))
                    local ty = t and t.piece and t.piece.type
                    if ty then
                        n = n + 1
                        for _, d in ipairs({ { 1, 0 }, { 0, 1 } }) do
                            local u = b:SafeRetrieve(Point:New(x + d[1], y + d[2]))
                            if u and u.piece and u.piece.type == ty then near = near + 1 end
                        end
                    end
                end
            end
            return n, near
        end
        local function keep()
            local out = {}
            local b = board()
            for y = 1, size.y do
                for x = 1, size.x do
                    local t = b:SafeRetrieve(Point:New(x, y))
                    out[#out + 1] = { t = t, piece = t.piece, shield = t.piece and t.piece.shield and t.piece.shield.level }
                end
            end
            return out
        end
        local function putBack(k)
            for _, e in ipairs(k) do
                e.t.piece = e.piece
                if e.shield and e.piece.shield then e.piece.shield.level = e.shield end
                if e.piece then e.piece.surveyed = false end
            end
        end
        -- (Each push there is: the side's key, the tile of its strip, the direction and the board's first tile.)
        local moves = {}
        for key, area in pairs(input.stagingAreas) do
            local d = area.dir
            for i = 1, math.max(area.size.x, area.size.y) do
                local strip = area.size.x > 1 and Point:New(i, 1) or Point:New(1, i)
                local first
                if d == "n" then first = Point:New(i, size.y)
                elseif d == "e" then first = Point:New(1, i)
                elseif d == "s" then first = Point:New(i, 1)
                else first = Point:New(size.x, i) end
                moves[#moves + 1] = { key = key, area = area, dir = d, strip = strip, first = first }
            end
        end
        local function tryPush(m, ty)
            local dir = MakeDirection(m.dir)
            local ok, valid, steps = pcall(internal.IsValidMove, internal, m.first, dir)
            if not ok or not valid then return false end
            local off = dir:ToOffset()
            local at = Point:New(m.first.x + off.x * (steps - 1), m.first.y + off.y * (steps - 1))
            local t = board():SafeRetrieve(at)
            t.piece = internal:GeneratePiece(ty)
            pcall(internal.TileRemoval, internal, at)
            return true
        end
        local function waiting(dirKey)
            local p = data.StagingAreaPieces[dirKey]
            return p and p.type
        end
        local function choose()
            local best, bestScore
            for _, m in ipairs(moves) do
                local ty = waiting(m.dir)
                if ty then
                    local k = keep()
                    if tryPush(m, ty) then
                        local n1, near1 = pieces()
                        local score = -n1 * 100 + near1 * 3
                        if n1 > 0 then
                            -- (One push ahead: this side's next piece is the one that comes next.)
                            local after = -1e9
                            local nextTy = data.NextPiece and data.NextPiece.type
                            for _, m2 in ipairs(moves) do
                                local ty2 = m2.dir == m.dir and nextTy or waiting(m2.dir)
                                if ty2 then
                                    local k2 = keep()
                                    if tryPush(m2, ty2) then
                                        local n2, near2 = pieces()
                                        local s2 = -n2 * 100 + near2 * 3
                                        if s2 > after then after = s2 end
                                    end
                                    putBack(k2)
                                end
                            end
                            if after > -1e9 then score = math.max(score, after) * 1 + score * 0.01 end
                        else
                            score = 1e9
                        end
                        if not bestScore or score > bestScore then best, bestScore = m, score end
                    end
                    putBack(k)
                    A.breathe(20)
                end
            end
            return best
        end
        local function enabled()
            for _, m in ipairs(moves) do
                local hs = input.stagingAreaHotspots and input.stagingAreaHotspots[m.key]
                local _, r = recordWithRef(hs and hs.refFile)
                if r and r.krolActive then return true end
            end
            return false
        end
        for _ = 1, 400 do
            local st = actorState(gm)
            if st == "Won" then return end
            if st == "Lost" then return "stuck the game was lost" end
            if not A.until_(function() return enabled() or actorState(gm) ~= "Playing" end, 15000) then return "stuck the sides never took a push" end
            if actorState(gm) ~= "Playing" then
                A.wait(500)
            else
                local m = choose()
                if not m then return "stuck no push is open" end
                local hs = input.stagingAreaHotspots[m.key]
                local rec = recordWithRef(hs.refFile)
                local a = m.area
                local x = a.origin.x + a.tileSpacing.x * (m.strip.x - 1) + a.tileSize.x / 2
                local y = a.origin.y + a.tileSpacing.y * (m.strip.y - 1) + a.tileSize.y / 2
                local sx, sy = A.toScreen(rec, x, y)
                coroutine.yield(string.format("click %d %d", sx, sy))
                A.wait(300)
                A.until_(function() return enabled() or actorState(gm) ~= "Playing" end, 15000)
            end
        end
        return "stuck too many pushes"
    end,
}

-- ── tiles slid into one gap until each is in its place (a sliding-tile puzzle) ──
-- The puzzle keeps its tiles by the place they are in (`slots`, each with its row, column and the place it belongs in,
-- `correctIdx`), the gap's row and column, and its rule of moving (CanMoveTo, MoveTile); its table gives the rows and
-- columns. Its test is that every tile is in the place it belongs in. The moves are found by a search weighted toward
-- the tiles' distance from their places, and each is played by the moving tile's own control that is active (the
-- one that slides it toward the gap).
local function slideTiles(c)
    local p, input = backing(c.made), c.input
    if type(p) ~= "table" or type(input) ~= "table" then return nil end
    if type(rawget(p, "slots")) ~= "table" or type(rawget(p, "MoveTile")) ~= "function" or type(rawget(p, "CanMoveTo")) ~= "function" then return nil end
    if type(input.rows) ~= "number" or type(input.cols) ~= "number" or p.emptyRow == nil then return nil end
    return p, input.rows, input.cols
end
-- (A path of gap moves from a board (a list: place -> the place its tile belongs in, 0 for the gap) to the board
-- where each tile is in its place: the list of places whose tile is slid into the gap, in turn.)
function A.slidePath(board, R, C, goalGap)
    local N = R * C
    local goalRow, goalCol = {}, {}
    for i = 1, N do goalRow[i], goalCol[i] = math.floor((i - 1) / C), (i - 1) % C end
    local function h(b)
        local d = 0
        for i = 1, N do
            local t = b[i]
            if t ~= 0 then d = d + math.abs(goalRow[t] - goalRow[i]) + math.abs(goalCol[t] - goalCol[i]) end
        end
        return d
    end
    local function key(b)
        local s = {}
        for i = 1, N do s[i] = string.char(b[i] + 40) end
        return table.concat(s)
    end
    local heap = {}
    local function push(item)
        heap[#heap + 1] = item
        local i = #heap
        while i > 1 do
            local up = math.floor(i / 2)
            if heap[up].f <= heap[i].f then break end
            heap[up], heap[i] = heap[i], heap[up]
            i = up
        end
    end
    local function pop()
        local top = heap[1]
        local last = table.remove(heap)
        if #heap > 0 then
            heap[1] = last
            local i = 1
            while true do
                local l, r, m = i * 2, i * 2 + 1, i
                if heap[l] and heap[l].f < heap[m].f then m = l end
                if heap[r] and heap[r].f < heap[m].f then m = r end
                if m == i then break end
                heap[m], heap[i] = heap[i], heap[m]
                i = m
            end
        end
        return top
    end
    local gap
    for i = 1, N do if board[i] == 0 then gap = i end end
    local seen = { [key(board)] = true }
    push({ b = board, gap = gap, g = 0, f = 3 * h(board), path = nil })
    local W = 3
    local count = 0
    while #heap > 0 do
        local node = pop()
        count = count + 1
        A.breathe(3000)
        if count > 400000 then return nil end
        local hb = h(node.b)
        if hb == 0 then
            local out, at = {}, node.path
            while at do table.insert(out, 1, at.from) at = at.prev end
            return out
        end
        local gr, gc = math.floor((node.gap - 1) / C), (node.gap - 1) % C
        for _, d in ipairs({ { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } }) do
            local r, cc = gr + d[1], gc + d[2]
            if r >= 0 and r < R and cc >= 0 and cc < C then
                local from = r * C + cc + 1
                local b = {}
                for i = 1, N do b[i] = node.b[i] end
                b[node.gap], b[from] = b[from], 0
                local k = key(b)
                if not seen[k] then
                    seen[k] = true
                    push({ b = b, gap = from, g = node.g + 1, f = node.g + 1 + W * h(b), path = { from = from, prev = node.path } })
                end
            end
        end
    end
    return nil
end
A.kinds[#A.kinds + 1] = {
    name = "tiles slid into one gap until each is in its place",
    fits = function(c) return slideTiles(c) ~= nil end,
    won = function(c)
        local p = slideTiles(c)
        if p and p.Win == true then return true, "puzzle.Win" end
        return false
    end,
    solve = function(c)
        local p, R, C = slideTiles(c)
        local N = R * C
        local board, used = {}, {}
        for i = 1, N do
            local s = p.slots[i]
            board[i] = s and s.correctIdx or 0
            if s then used[s.correctIdx] = true end
        end
        local goalGap
        for i = 1, N do if not used[i] then goalGap = i end end
        -- (The gap belongs in the place no tile belongs in: it is counted as that place's tile, 0.)
        local path = A.slidePath(board, R, C, goalGap)
        if not path then return "stuck no way to slide the tiles into their places was found" end
        for _, from in ipairs(path) do
            local s = p.slots[from]
            if not s then return "stuck the board is not as worked out" end
            local hs
            for _, name in ipairs({ "slideUp", "slideDown", "slideLeft", "slideRight" }) do
                local h = s[name]
                local ok, on = pcall(function() return backing(h).krolActive end)
                if h and ok and on then hs = h end
            end
            if not hs then return "stuck no control slides the tile" end
            A.press(hs, "tile")
            A.wait(150)
        end
        A.wait(1000)
    end,
}

-- ── a bow drawn and loosed at a target (archery) ──
-- The puzzle's model keeps a bow (Draw, Release, isDrawn, isNocking), an arrow, a target (its place, how it moves, its
-- zones each with its points, the distance, and its own test of a hit, IsHit) and the obstacles that may cover it;
-- the view draws the bow while the button is held and looses at the crosshair when it is let go, the crosshair and the
-- scene panned by where the pointer is. Each shot is aimed by the target's own rule: where it will be when the arrow
-- reaches it (its place now, moved on by its speed over the time until the bow is let go and the arrow's flight),
-- at the middle of its best zone, with the pointer put where the view's panning brings the crosshair to that point;
-- the bow is drawn there, held until it is drawn, and let go. A shot is begun only while no obstacle will cover the
-- target when the arrow reaches it, by the obstacles' own timers. The puzzle is done as its table says.
local function archery(c)
    local input = c.input
    if type(input) ~= "table" or type(input.targetData) ~= "table" or type(input.crosshair) ~= "table" then return nil end
    local model, view
    for _, st in ipairs(A.streamList and A.streamList() or {}) do
        for _, rec in ipairs(st.records or {}) do
            local r = backing(rec)
            if type(r) == "table" and type(r.OnLeftUp) == "function" and type(r.OnLeftDown) == "function" and type(r.OnNewFrame) == "function" then
                if upvalueOf(r.OnLeftUp, "crosshairOvl") and upvalueOf(r.OnNewFrame, "background") then view = r end
            end
        end
    end
    if not view then return nil end
    local vm = upvalueOf(view.OnLeftUp, "viewModel")
    if vm == nil then return nil end
    local ok, bow, target = pcall(function() return vm.bow, vm.target end)
    if not ok or bow == nil or target == nil then return nil end
    model = vm
    return input, model, view
end
A.kinds[#A.kinds + 1] = {
    name = "a bow drawn and loosed at a target",
    fits = function(c) return archery(c) ~= nil end,
    solve = function(c)
        local input, model, view = archery(c)
        local f = view.OnNewFrame
        local background, bowT = upvalueOf(f, "background"), upvalueOf(f, "bowTransformer")
        local cross = upvalueOf(view.OnLeftUp, "crosshairOvl")
        local env = getfenv(view.OnLeftUp)
        local vsize = (env.Viewport or Viewport).size
        local cx, cy = vsize.center.x, vsize.center.y
        local shiftX = (input.playArea.width - vsize.width) / 2
        local shiftY = (input.playArea.height - vsize.height) / 2
        local function clamp(lo, v, hi) if v < lo then return lo elseif v > hi then return hi end return v end
        -- (Where the crosshair fires, in the play area's figures, for the pointer at x, y.)
        local function fires(x, y)
            local bgx = clamp(-0.5 * background.panXRange, cx - x, 0.5 * background.panXRange)
            local bgy = clamp(-0.5 * background.panYRange, cy - y, 0.5 * background.panYRange)
            local bx = clamp(-0.5 * bowT.panXRange + bowT.panXOffset, x - cx, 0.5 * bowT.panXRange + bowT.panXOffset)
            local by = clamp(-0.5 * bowT.panYRange + bowT.panYOffset, y - cy, 0.5 * bowT.panYRange + bowT.panYOffset)
            local off = input.crosshair.offsetFromCursor
            return off.x + cx + bx - bgx + shiftX, off.y + cy + by - bgy + shiftY
        end
        local function pointerFor(wx, wy)
            local off = input.crosshair.offsetFromCursor
            local x = (wx - shiftX - off.x + cx) / 2
            local y = (wy - shiftY - off.y + cy) / 2
            -- (Where the panning stops, the nearest pointer by steps.)
            local best, bx, by = nil, x, y
            for _ = 1, 3 do
                for dy = -64, 64, 4 do
                    for dx = -64, 64, 4 do
                        local fx, fy = fires(x + dx, y + dy)
                        local d = (fx - wx) ^ 2 + (fy - wy) ^ 2
                        if not best or d < best then best, bx, by = d, x + dx, y + dy end
                    end
                end
                x, y = bx, by
            end
            return bx, by, best
        end
        local function bestZone()
            local z, pts = nil, -1
            for _, zone in ipairs(model.target.hitZones or {}) do
                if (zone.points or 0) > pts then z, pts = zone, zone.points or 0 end
            end
            return z
        end
        local HOLD = 14  -- (the steps the button is held, a tenth of a second each, for the bow to be drawn)
        local function clear(lead)
            -- (Whether no obstacle covers the target `lead` seconds from now, by its own timers at 15 frames a second.)
            local okAll = true
            pcall(function()
                for _, v in model.obstacles:Iter() do
                    local fr = lead * 15
                    if v.activeSub ~= 0 then
                        okAll = false
                    else
                        local left = (v.delayTimer.lastFrame or 0) - (v.delayTimer.frame or 0)
                        if left < fr + 3 then okAll = false end
                    end
                end
            end)
            return okAll
        end
        local shots, waits = 0, 0
        local releaseAt
        while input.done ~= true and shots < 40 do
            if not A.until_(function()
                return input.done == true or (model.masterEnabled and not model.bow.isDrawn and not model.bow.isNocking and not model.bow.isDenocking
                    and model.target.enteredPlay and not model.target.leftPlay)
            end, 30000) then
                if input.done == true then break end
                return "stuck the bow never became ready"
            end
            if input.done == true then break end
            local tgt = model.target
            local flight = tgt.distance / input.arrowVelocity
            local release = releaseAt or (0.1 + HOLD * 0.1)
            local lead = release + flight
            local z = bestZone()
            local mv = tgt.moveV
            local px = tgt.curPosition.x + mv.x * lead + (z and z.offset and z.offset.x or 0)
            local py = tgt.curPosition.y + mv.y * lead + (z and z.offset and z.offset.y or 0)
            -- (A moving target that would be out of play by then is let come round; an obstacle is waited out.)
            local inPlay = px > input.playArea.left + 40 and px < input.playArea.right - 40
            waits = waits + 1
            if waits > 3000 then return "stuck no shot could be begun" end
            if not inPlay or (not clear(lead) and waits % 200 ~= 0) then
                A.wait(100)
            elseif select(3, pointerFor(px, py)) > 25 and waits % 200 ~= 0 then
                -- (A point the panning cannot bring the crosshair to yet is waited for.)
                A.wait(100)
            else
                local x, y = pointerFor(px, py)
                local v = A.sceneView and A.sceneView() or { x = 0, y = 0, s = 1 }
                local sx, sy = math.floor(v.x + x * v.s + 0.5), math.floor(v.y + y * v.s + 0.5)
                local pts = {}
                for _ = 1, HOLD do pts[#pts + 1] = sx .. " " .. sy end
                local before = tgt.curPosition.x
                coroutine.yield("path " .. table.concat(pts, " "))
                -- (How long the shot took to be let go, as the target's own movement tells it, for the next aim.)
                if math.abs(mv.x) > 1 and tgt.curPosition.x ~= before then
                    local took = (tgt.curPosition.x - before) / mv.x
                    if took > 0.5 and took < 5 then releaseAt = took - 0.1 end
                end
                shots = shots + 1
                A.wait(300)
            end
        end
        A.wait(1500)
        if input.done ~= true then return "stuck the rounds did not end" end
    end,
}

-- ── darts thrown at a board counted down to a score (darts) ──
-- The puzzle keeps its darts (one a round), the board's sectors (each an angle and its score), the round and the
-- score left, and the hand's sway: an offset eased from the last toward the next over a set time, then a new one
-- drawn. Its table gives the board's middle, the rings' radii, where the dart lands from the pointer, and the rule of
-- winning (down to exactly 0, and on the last round). Each throw's aim is chosen by the board's own scoring: of the
-- scores one dart can make (each sector's single, double and triple rings, the bull and its ring, or a miss), the
-- one that begins the likeliest way to win with the darts left, each score as likely as the room its place leaves
-- for error; the dart is thrown at that place's middle, the sway it will have when the click is taken worked out from
-- the hand's own offsets (thrown only early in an easing, before a new offset is drawn), and the time a click takes
-- learned from where each dart landed.
local function dartBoard(c)
    local p, input = backing(c.made), c.input
    if type(p) ~= "table" or type(input) ~= "table" then return nil end
    if type(rawget(p, "darts")) ~= "table" or type(rawget(p, "dartboard")) ~= "table" or type(rawget(p, "AdvanceRound")) ~= "function" then return nil end
    if not (input.boardCenter and input.bullseyeRadius and input.tripleInnerRadius and input.doubleOuterRadius and input.aimOffset and input.hitOffset) then return nil end
    return p, input
end
A.kinds[#A.kinds + 1] = {
    name = "darts thrown at a board counted down to a score",
    fits = function(c) return dartBoard(c) ~= nil end,
    solve = function(c)
        local p, inp = dartBoard(c)
        local cx, cy = inp.boardCenter.x, inp.boardCenter.y
        local board = p.dartboard
        local n = #board - 1
        local width = math.pi * 2 / n
        local SIGMA = 2.5
        local function chance(tol) return 1 - math.exp(-(tol * tol) / (2 * SIGMA * SIGMA)) end
        -- (Each score a dart can make, at its roomiest place: its point and the room it leaves.)
        local places = {}
        local function add(v, r, th, tol)
            if tol <= 0 then return end
            local e = places[v]
            if not e or tol > e.tol then places[v] = { v = v, x = cx + r * math.cos(th), y = cy - r * math.sin(th), tol = tol } end
        end
        for i = 1, n do
            local th, s = width * (i - 1), board[i].score
            local half = math.sin(width / 2)
            local r1 = (inp.greenRingRadius + inp.tripleInnerRadius) / 2
            add(s, r1, th, math.min((inp.tripleInnerRadius - inp.greenRingRadius) / 2, r1 * half))
            local r2 = (inp.tripleOuterRadius + inp.doubleInnerRadius) / 2
            add(s, r2, th, math.min((inp.doubleInnerRadius - inp.tripleOuterRadius) / 2, r2 * half))
            local r3 = (inp.tripleInnerRadius + inp.tripleOuterRadius) / 2
            add(s * 3, r3, th, math.min((inp.tripleOuterRadius - inp.tripleInnerRadius) / 2, r3 * half))
            local r4 = (inp.doubleInnerRadius + inp.doubleOuterRadius) / 2
            add(s * 2, r4, th, math.min((inp.doubleOuterRadius - inp.doubleInnerRadius) / 2, r4 * half))
        end
        add(50, 0, 0, inp.bullseyeRadius)
        add(25, (inp.bullseyeRadius + inp.greenRingRadius) / 2, math.pi / 2, (inp.greenRingRadius - inp.bullseyeRadius) / 2)
        add(0, inp.doubleOuterRadius + 45, math.pi * 1.5, 30)
        -- (A place whose pointer would lie on another place that takes the click, in front, is left out.)
        local others = {}
        for _, cl in ipairs(A.clickables()) do
            local o = cl.r.onScreen
            if cl.r ~= p and o and type(o.right) == "number" then others[#others + 1] = o end
        end
        local sway = inp.bobbleRadius or 0
        local function covered(e)
            local x, y = e.x + inp.aimOffset.x - inp.hitOffset.x, e.y + inp.aimOffset.y - inp.hitOffset.y
            for _, o in ipairs(others) do
                if x >= o.left - sway and x <= o.right + sway and y >= o.top - sway and y <= o.bottom + sway then return true end
            end
            return false
        end
        local list = {}
        for _, e in pairs(places) do if not covered(e) then list[#list + 1] = e end end
        -- (The likeliest way to win from a score left with darts left, under the puzzle's rule.)
        local exact, onLast = inp.winOnExactlyZero, inp.winOnLastRound
        local memo = {}
        local function best(left, darts)
            local key = left * 100 + darts
            if memo[key] then return memo[key][1], memo[key][2] end
            local bp, bv = 0, nil
            if darts > 0 then
                for _, e in ipairs(list) do
                    local after = left - e.v
                    local last = darts == 1
                    local okHere
                    if exact then okHere = after >= 0 and (after > 0 or last or not onLast) else okHere = true end
                    if okHere then
                        local pr
                        if after <= 0 and (not onLast or last) and (not exact or after == 0) then pr = 1
                        elseif after <= 0 then pr = 0
                        elseif last then pr = 0
                        else pr = select(1, best(after, darts - 1)) end
                        pr = pr * chance(e.tol)
                        if pr > bp then bp, bv = pr, e end
                    end
                end
            end
            memo[key] = { bp, bv }
            return bp, bv
        end
        local click = 0.15
        local dur = inp.bobbleDuration
        for _ = 1, #p.darts + 2 do
            if p.over then break end
            local dart = p.darts[p.round]
            if not dart then break end
            local _, e = best(p.score, #p.darts - p.round + 1)
            if not e then return "stuck no way to win is left" end
            -- (Thrown early in an easing of the sway, so the offset at the click is the one worked out.)
            local ready = false
            for _ = 1, 200 do
                if p.elapsedTime ~= nil and p.offset and p.oldOffset and p.elapsedTime + click < dur * 0.6 and p.elapsedTime > 0 then ready = true break end
                A.wait(20)
            end
            if not ready then return "stuck the sway could not be read" end
            local el, old, new = p.elapsedTime, { x = p.oldOffset.x, y = p.oldOffset.y }, { x = p.offset.x, y = p.offset.y }
            local f = math.min(1, (el + click) / dur)
            local bx, by = old.x + f * (new.x - old.x), old.y + f * (new.y - old.y)
            local x = e.x + inp.aimOffset.x - inp.hitOffset.x - bx
            local y = e.y + inp.aimOffset.y - inp.hitOffset.y - by
            local round = p.round
            A.click(x, y)
            -- (Where it landed tells how long the click took, for the next throw.)
            local o = dart.anim.onScreen
            if o and o.left and math.abs(new.x - old.x) > 2 then
                local seen = o.left - x + inp.aimOffset.x
                local g = (seen - old.x) / (new.x - old.x)
                local took = g * dur - el
                if took > 0 and took < 0.5 then click = took end
            end
            A.until_(function() return p.over or p.round ~= round end, 8000)
            A.wait(300)
        end
        A.wait(1500)
    end,
}

-- ── a beam led by turning mirrors on a grid (mirrors) ──
-- The puzzle keeps its mirrors on a grid, each with the way it faces (`normal`, a direction) and a hotspot that turns
-- it by the puzzle's step (`spinDir`) while the beam lights it; its table gives where the beam starts and the tile and
-- heading it must reach. The beam goes straight from tile to tile and is turned by each mirror it meets (its heading
-- reflected in the mirror's facing), lighting it. The facings that lead the beam to its goal are found by a search
-- over turns of the lit mirrors, by that rule and the puzzle's own directions, and each turn is played by the
-- mirror's own hotspot.
local function mirrorBoard(c)
    local p, input = backing(c.made), c.input
    if type(p) ~= "table" or type(input) ~= "table" then return nil end
    local mirrors = rawget(p, "mirrors") or rawget(p, "StaticMirrors")
    if type(mirrors) ~= "table" or type(rawget(p, "TraceLight")) ~= "function" or rawget(p, "spinDir") == nil then return nil end
    local b = input.beams
    if type(b) ~= "table" or type(b.start) ~= "table" or type(b.win) ~= "table" then return nil end
    local m1 = mirrors[1]
    if type(m1) ~= "table" or m1.normal == nil or (m1.hotspot or m1.rotateRightHotspot) == nil then return nil end
    return p, input, mirrors
end
A.kinds[#A.kinds + 1] = {
    name = "a beam led by turning mirrors on a grid",
    fits = function(c) return mirrorBoard(c) ~= nil end,
    solve = function(c)
        local p, input, mirrors = mirrorBoard(c)
        local env = getfenv(p.TraceLight)
        local MakeDirection = env.MakeDirection
        local grid = p.grid
        local index = {}
        for i, m in ipairs(mirrors) do index[m] = i end
        local function trace(normals)
            local lit = {}
            local tile = Point:New(input.beams.start.index.x, input.beams.start.index.y)
            local dir = MakeDirection(input.beams.start.dir)
            local win = input.beams.win
            for _ = 1, 400 do
                if tile.x == win.index.x and tile.y == win.index.y and dir.string == win.dir then return true, lit end
                local obj = grid:Retrieve(tile)
                local i = obj and index[obj]
                if i then
                    lit[i] = true
                    dir.vector = dir.vector:Reflect(normals[i].vector)
                end
                tile = tile + dir.offset
                if not grid:TileIsValid(tile) then return false, lit end
            end
            return false, lit
        end
        -- (The beam followed from its start; at each mirror it meets that is not yet settled, each facing the mirror's
        -- turns give it is tried in turn, the mirrors settled so far kept: the turns of the mirrors in the order the
        -- beam meets them.)
        local start = {}
        for i, m in ipairs(mirrors) do start[i] = m.normal end
        local facing, turns, order = {}, {}, {}
        local tries = 0
        local found
        local function go()
            tries = tries + 1
            A.breathe(200)
            if tries > 200000 then return false end
            local normals = {}
            for i, n in ipairs(start) do normals[i] = facing[i] or n end
            local tile = Point:New(input.beams.start.index.x, input.beams.start.index.y)
            local dir = MakeDirection(input.beams.start.dir)
            local win = input.beams.win
            local been = {}
            for _ = 1, 400 do
                if tile.x == win.index.x and tile.y == win.index.y and dir.string == win.dir then return true end
                local at = tile.x .. "," .. tile.y .. dir.string
                if been[at] then return false end
                been[at] = true
                -- (A wall the puzzle keeps on a tile's right side stops a beam crossing it, either way.)
                if dir.vector.x == 1 then
                    local before = grid:SafeRetrieve(Point:New(tile.x - 1, tile.y))
                    if type(before) == "table" and before.RightWall then return false end
                end
                local obj = grid:SafeRetrieve(tile)
                local i = obj and index[obj]
                if type(obj) == "table" and obj.RightWall == true and math.floor(dir.vector.x) == -1 then return false end
                if type(obj) == "table" and not i and obj.Mirror ~= nil and obj.RightWall ~= false and not (obj.RightWall == true and math.floor(dir.vector.x) ~= -1) then return false end
                if i and not facing[i] then
                    local n, tried = start[i], {}
                    for t = 0, 3 do
                        local k = string.format("%.2f", n.angle % math.pi)
                        if not tried[k] then
                            tried[k] = true
                            facing[i], turns[i] = n, t
                            order[#order + 1] = i
                            if go() then return true end
                            order[#order] = nil
                        end
                        n = n + p.spinDir
                    end
                    facing[i], turns[i] = nil, nil
                    return false
                end
                if i then dir.vector = dir.vector:Reflect(normals[i].vector) end
                tile = tile + dir.offset
                if not grid:TileIsValid(tile) then return false end
            end
            return false
        end
        if go() then
            found = {}
            for _, i in ipairs(order) do for _ = 1, turns[i] do found[#found + 1] = i end end
        end
        if not found then return "stuck no facings lead the beam to its goal" end
        for _, i in ipairs(found) do
            local m = mirrors[i]
            local hs = m.hotspot or m.rotateRightHotspot
            A.until_(function() return m.lit and not p.animTimer.active and A.onTop(hs) end, 30000)
            A.press(hs, "mirror " .. i)
            A.wait(200)
            A.until_(function() return not p.animTimer.active end, 5000)
        end
        A.wait(1000)
    end,
}

-- ── square pieces placed and turned so their touching sides match (an edge-matching square) ──
-- The puzzle keeps its slots in rows (each with hotspots to pick up, put down and swap a piece, and one that turns
-- the piece in it a quarter on a right click), its pieces (each with its sides by compass point, the angle it is
-- turned to, and whether it is fixed), and its own reading of a turned piece's side (GetCurSide); its table gives the
-- rows, the columns and which side matches which. Its test: every side touching another is the other's match. The
-- placing is found by a search slot by slot (each piece not yet placed, at each quarter turn, against the sides to
-- its left and above, read by the puzzle's own GetCurSide), the fixed pieces kept where they are; each piece is then
-- brought to its slot by picking up and swapping, and turned there by right clicks.
local function edgeSquare(c)
    local p, input = backing(c.made), c.input
    if type(p) ~= "table" or type(input) ~= "table" then return nil end
    if type(rawget(p, "slots")) ~= "table" or type(rawget(p, "pieces")) ~= "table" or type(rawget(p, "GetCurSide")) ~= "function" then return nil end
    if type(input.matches) ~= "table" or type(input.rows) ~= "number" or type(input.columns) ~= "number" then return nil end
    local s1 = p.slots[1]
    if type(s1) ~= "table" or not (s1.pickHotspot and s1.putHotspot and s1.swapHotspot and s1.spinHotspot) then return nil end
    return p, input
end
A.kinds[#A.kinds + 1] = {
    name = "square pieces placed and turned so their touching sides match",
    fits = function(c) return edgeSquare(c) ~= nil end,
    solve = function(c)
        local p, input = edgeSquare(c)
        local R, C = input.rows, input.columns
        local N = R * C
        local function side(piece, angle, dir) return p:GetCurSide({ angle = angle, sides = piece.sides }, dir) end
        local at, angleAt, used = {}, {}, {}
        local fixedIn = {}
        for k = 1, N do
            local pc = p.slots[k].piece
            if pc and pc.fixed then fixedIn[k] = pc end
        end
        local tries = 0
        local function fits(k, pc, a)
            local x, y = (k - 1) % C + 1, math.floor((k - 1) / C) + 1
            if x > 1 then
                local l = at[k - 1]
                if input.matches[side(l, angleAt[k - 1], "east")] ~= side(pc, a, "west") then return false end
            end
            if y > 1 then
                local u = at[k - C]
                if input.matches[side(u, angleAt[k - C], "south")] ~= side(pc, a, "north") then return false end
            end
            return true
        end
        local function go(k)
            tries = tries + 1
            A.breathe(2000)
            if tries > 500000 then return false end
            if k > N then return true end
            local f = fixedIn[k]
            if f then
                if not fits(k, f, f.angle) then return false end
                at[k], angleAt[k] = f, f.angle
                if go(k + 1) then return true end
                at[k] = nil
                return false
            end
            for _, pc in ipairs(p.pieces) do
                if not used[pc] and not pc.fixed then
                    for a = 0, 270, 90 do
                        if fits(k, pc, a) then
                            used[pc], at[k], angleAt[k] = true, pc, a
                            if go(k + 1) then return true end
                            used[pc], at[k] = nil, nil
                        end
                    end
                end
            end
            return false
        end
        if not go(1) then return "stuck no placing matches every side" end
        local v = A.sceneView and A.sceneView() or { x = 0, y = 0, s = 1 }
        local function still()
            return A.until_(function()
                for _, s in ipairs(p.slots) do if s.piece and p:NotRight(s.piece) then return false end end
                return true
            end, 5000)
        end
        for k = 1, N do
            local want = at[k]
            local slot = p.slots[k]
            if slot.piece ~= want then
                -- (The piece here taken up, the one wanted taken in its place by a swap, and put down here.)
                local from
                for j, s in ipairs(p.slots) do if s.piece == want then from = s end end
                if not from then return "stuck a piece is not in any slot" end
                A.pressFree(slot.pickHotspot, "pick")
                A.until_(function() return p.heldPiece ~= nil end, 3000)
                A.pressFree(from.swapHotspot, "swap")
                A.until_(function() return p.heldPiece == want end, 3000)
                A.pressFree(slot.putHotspot, "put")
                A.until_(function() return p.heldPiece == nil end, 3000)
                still()
            end
            for _ = 1, 4 do
                if slot.piece.angle % 360 == angleAt[k] then break end
                local o = input.slots[k]
                local x, y = (o.left + o.right) / 2, (o.top + o.bottom) / 2
                coroutine.yield(string.format("rclick %d %d", v.x + x * v.s, v.y + y * v.s))
                A.wait(200)
                still()
            end
        end
        A.wait(1500)
    end,
}

-- ── tokens moved between three stacks, never onto a smaller one (a tower) ──
-- The puzzle's state is a table of its scene's with three stacks (each its tokens, smallest number on top, and a
-- size), its tokens (each with a hotspot that takes it up while it is on top) and the token in hand; a place for each
-- stack puts the token in hand there while it is smaller than every token on it. Its goal: every token on the last
-- stack. The moves are the tower's own: each token, largest first, brought to where it must go once the smaller ones
-- are moved aside; each move is the token's hotspot, then the stack's.
local function towerOf(c)
    local p = backing(c.made)
    if type(p) ~= "table" or type(rawget(p, "GetStack0Size")) ~= "function" then return nil end
    local env = getfenv(p.GetStack0Size)
    for _, v in pairs(env) do
        if type(v) == "table" and type(rawget(v, "stack0")) == "table" and type(rawget(v, "stack2")) == "table" and type(rawget(v, "tokens")) == "table" then
            return v, env
        end
    end
end
A.kinds[#A.kinds + 1] = {
    name = "tokens moved between three stacks",
    fits = function(c) return towerOf(c) ~= nil end,
    solve = function(c)
        local T, env = towerOf(c)
        local stacks = { T.stack0, T.stack1, T.stack2 }
        local places = {}
        for _, v in pairs(env) do
            local b = backing(v)
            if type(b) == "table" and b.kind == "NavLogic" and b.stack then
                for i, s in ipairs(stacks) do if b.stack == s then places[i] = v end end
            end
        end
        if not (places[1] and places[2] and places[3]) then return "stuck the stacks' places were not found" end
        if not A.until_(function() return #T.tokens > 0 end, 10000) then return "stuck no tokens" end
        local n = #T.tokens
        local failed
        local function where(id)
            for i, s in ipairs(stacks) do
                for j = 1, s.size do if s.values[j].id == id then return i end end
            end
        end
        local function move(id, to)
            local tok = T.tokens[id]
            A.until_(function() return T.activeToken == -1 or T.activeToken < 0 end, 3000)
            A.pressFree(tok.hotspot, "token " .. id)
            if not A.until_(function() return T.activeToken == id end, 3000) then failed = "token " .. id .. " was not taken up" return false end
            A.pressFree(places[to], "stack " .. to)
            A.until_(function() return T.activeToken ~= id end, 3000)
            A.wait(100)
            if where(id) ~= to then failed = "token " .. id .. " was not put on stack " .. to return false end
            return true
        end
        local function put(k, to)
            if k == 0 then return true end
            local at = where(k)
            if at == to then return put(k - 1, to) end
            local other = 6 - at - to
            if not put(k - 1, other) then return false end
            if not move(k, to) then return false end
            return put(k - 1, to)
        end
        if not put(n, 3) then return "stuck a move was not taken: " .. tostring(failed) end
        A.wait(2000)
    end,
}

-- ── dials each turned with others it is joined to (joined dials) ──
-- The puzzle keeps its dials (each its value, the value it must show, `successState`, its number and the numbers of
-- the dials a turn of it moves, `associatedDials`, and a hotspot on each half that turns them down or up), and its own
-- step for a turn (incrementValues, decrementValues); its table gives the least and the most a dial shows. The turns
-- that bring every dial to its value are found by a search over the dials' values, each turn stepped by the puzzle's
-- own rule worked on a copy of the values; each is played by the dial's hotspot, the next once the dial takes clicks
-- again.
local function joinedDials(c)
    local p, input = backing(c.made), c.input
    if type(p) ~= "table" or type(input) ~= "table" or type(input.pointers) ~= "table" then return nil end
    if type(rawget(p, "dials")) ~= "table" or type(rawget(p, "incrementValues")) ~= "function" or type(rawget(p, "decrementValues")) ~= "function" then return nil end
    local d = p.dials[1]
    if type(d) ~= "table" or d.successState == nil or type(d.associatedDials) ~= "table" or not d.leftHS or not d.rightHS then return nil end
    return p, input
end
A.kinds[#A.kinds + 1] = {
    name = "dials each turned with others it is joined to",
    fits = function(c) return joinedDials(c) ~= nil end,
    solve = function(c)
        local p, input = joinedDials(c)
        local dials = p.dials
        -- (A turn worked on a copy of the values by the puzzle's own step: its dials given stand-ins holding them.)
        local function step(values, k, up)
            local real = {}
            for i, d in ipairs(dials) do real[i] = d.value d.value = values[i] end
            local wonWas = p.won
            pcall(function()
                if up then p:incrementValues(dials[k].associatedDials) else p:decrementValues(dials[k].associatedDials) end
            end)
            local out = {}
            for i, d in ipairs(dials) do out[i] = d.value d.value = real[i] end
            p.won = wonWas
            return out
        end
        local function key(v) return table.concat(v, ",") end
        local start, goal = {}, {}
        for i, d in ipairs(dials) do start[i] = d.value goal[i] = d.successState end
        local goalKey = key(goal)
        local queue, head = { { v = start } }, 1
        local seen = { [key(start)] = true }
        local found
        while queue[head] and head < 300000 do
            local node = queue[head]
            head = head + 1
            A.breathe(300)
            if key(node.v) == goalKey then found = node break end
            for k = 1, #dials do
                for _, up in ipairs({ true, false }) do
                    local nv = step(node.v, k, up)
                    local nk = key(nv)
                    if not seen[nk] then
                        seen[nk] = true
                        queue[#queue + 1] = { v = nv, prev = node, k = k, up = up }
                    end
                end
            end
        end
        if not found then return "stuck no turns bring every dial to its value" end
        local moves = {}
        while found.prev do table.insert(moves, 1, found) found = found.prev end
        for _, m in ipairs(moves) do
            local d = dials[m.k]
            local hs = m.up and d.rightHS or d.leftHS
            local function ready(h) local b = backing(h) return b.krolActive and not b.done end
            A.until_(function() return ready(d.leftHS) and ready(d.rightHS) end, 5000)
            A.pressFree(hs, "dial " .. m.k)
            A.wait(150)
        end
        A.wait(1500)
    end,
}

-- ── an amount shared out among the tanks open, pour by pour, until all hold the same (tanks filled) ──
-- The puzzle keeps its tanks (each with a valve that opens or shuts it and a readout of what it holds) and its pours
-- (each a toggle used once), and its table gives the amount a pour shares out among the open tanks (each its share,
-- rounded by the scripts' own rounding). Its test: once every pour is spent, every tank holds the same. The valves open
-- for each pour are found by a search over the pours (the pours being alike, their choices taken in order), cut short
-- where the tanks are further apart than the pours left could close; each pour is played by setting the valves with
-- their own toggles and then the pour's.
local function tanksOf(c)
    local p, input = backing(c.made), c.input
    if type(p) ~= "table" or type(input) ~= "table" or type(input.pours) ~= "table" or type(input.pours.amount) ~= "number" then return nil end
    if type(rawget(p, "tanks")) ~= "table" or type(rawget(p, "pours")) ~= "table" or type(rawget(p, "StartPour")) ~= "function" then return nil end
    local t = p.tanks[1]
    if type(t) ~= "table" or t.valve == nil or t.readout == nil then return nil end
    return p, input
end
A.kinds[#A.kinds + 1] = {
    name = "an amount shared out among the open tanks until all hold the same",
    fits = function(c) return tanksOf(c) ~= nil end,
    solve = function(c)
        local p, input = tanksOf(c)
        local round = math.round or function(x) return math.floor(x + 0.5) end
        local n, P = #p.tanks, #p.pours
        local amount = input.pours.amount
        local held = {}
        for i, t in ipairs(p.tanks) do held[i] = t.readout.value end
        local masks = {}
        for m = 1, 2 ^ n - 1 do masks[#masks + 1] = m end
        local function bit(m, i) return math.floor(m / 2 ^ (i - 1)) % 2 == 1 end
        local share = {}
        for _, m in ipairs(masks) do
            local k = 0
            for i = 1, n do if bit(m, i) then k = k + 1 end end
            share[m] = round(amount / k)
        end
        local chosen = {}
        local tries = 0
        local seen = {}
        local function go(r, from)
            tries = tries + 1
            A.breathe(3000)
            if tries > 3000000 then return false end
            local lo, hi = math.huge, -math.huge
            for i = 1, n do lo, hi = math.min(lo, held[i]), math.max(hi, held[i]) end
            if r == 0 then return lo == hi end
            if hi - lo > amount * r then return false end
            local key = r .. ":" .. from .. ":" .. table.concat(held, ",")
            if seen[key] then return false end
            seen[key] = true
            for mi = from, #masks do
                local m = masks[mi]
                local s = share[m]
                for i = 1, n do if bit(m, i) then held[i] = held[i] + s end end
                chosen[P - r + 1] = m
                if go(r - 1, mi) then return true end
                for i = 1, n do if bit(m, i) then held[i] = held[i] - s end end
            end
            return false
        end
        local spent = 0
        for _, pr in ipairs(p.pours) do if pr.spent then spent = spent + 1 end end
        if spent > 0 then return "stuck the pours were begun already" end
        if not go(P, 1) then return "stuck no pours bring every tank to the same" end
        local function middle(o) return (o.left + o.right) / 2, (o.top + o.bottom) / 2 end
        for k = 1, P do
            local m = chosen[k]
            for i, t in ipairs(p.tanks) do
                if bit(m, i) ~= (t.valve.down and true or false) then
                    A.until_(function() return not p.pouring end, 8000)
                    A.clickRect(t.valve.onScreen)
                    A.wait(200)
                end
            end
            local pour = p.pours[k]
            A.until_(function() return not p.pouring end, 8000)
            A.clickRect(pour.toggle.onScreen)
            A.wait(300)
            A.until_(function() return not p.pouring end, 10000)
            A.wait(200)
        end
        A.wait(1500)
    end,
}

-- ── people seated where the chart names them (a seating chart) ──
-- The puzzle keeps its seats (each the name of the one who belongs there, `correctName`, the group it takes, the side
-- of the chart it counts toward, and hotspots to pick up, put down and swap a person) and its people (each a name and
-- a group); its own check marks each side right once every seat of it holds the one it names. Each seat is filled in
-- turn: the one it names is picked up, and whoever is held is then put where they belong (a swap where someone sits
-- there), else in an empty seat that takes their group. Won is every side the seats name marked right.
local function seatingChart(c)
    local p = backing(c.made)
    if type(p) ~= "table" or type(rawget(p, "seats")) ~= "table" or type(rawget(p, "guests")) ~= "table" or type(rawget(p, "CheckForWin")) ~= "function" then return nil end
    local s = p.seats[1]
    if type(s) ~= "table" or not (s.pickHotspot and s.putHotspot and s.swapHotspot) then return nil end
    return p
end
A.kinds[#A.kinds + 1] = {
    name = "people seated where the chart names them",
    fits = function(c) return seatingChart(c) ~= nil end,
    won = function(c)
        local p = seatingChart(c)
        if not p then return false end
        local sides = {}
        for _, s in ipairs(p.seats) do if s.side and s.correctName then sides[s.side] = true end end
        if not next(sides) then return false end
        for side in pairs(sides) do if p[side] ~= true then return false end end
        return true, "every side of the chart marked right"
    end,
    solve = function(c)
        local p = seatingChart(c)
        local function seatOf(name)
            for _, s in ipairs(p.seats) do if s.guest and s.guest.name == name then return s end end
        end
        local function right(s) return not s.correctName or (s.guest and s.guest.name == s.correctName) end
        local function takes(s, g) return not s.group or s.group == g.group end
        for _ = 1, #p.seats * 3 do
            if p.heldGuest == nil then
                local todo
                for _, s in ipairs(p.seats) do if not right(s) then todo = s break end end
                if not todo then break end
                local from = seatOf(todo.correctName)
                if not from then return "stuck no one by the name a seat wants is seated" end
                A.pressFree(from.pickHotspot, "pick " .. todo.correctName)
                if not A.until_(function() return p.heldGuest ~= nil end, 3000) then return "stuck no one was picked up" end
            end
            -- (Whoever is held goes where they belong, else to an empty seat of their group.)
            for _ = 1, #p.seats + 2 do
                local h = p.heldGuest
                if not h then break end
                local to
                for _, s in ipairs(p.seats) do if s.correctName == h.name and not right(s) then to = s break end end
                if not to then
                    for _, s in ipairs(p.seats) do if not s.guest and takes(s, h) then to = s break end end
                end
                if not to then return "stuck no seat takes " .. tostring(h.name) end
                A.pressFree(to.guest and to.swapHotspot or to.putHotspot, "seat for " .. tostring(h.name))
                A.until_(function() return p.heldGuest ~= h end, 3000)
                if p.heldGuest == h then return "stuck " .. tostring(h.name) .. " was not seated" end
            end
        end
        A.wait(1500)
    end,
}

-- ── switches on a board turned on so that none is in line with another (queens) ──
-- The puzzle keeps a board of rows of switches (each on or off, with its hotspot), a count of those on, and its own
-- check (CheckSolution: as many on as there are rows, none threatened along its row, column or diagonals). One switch
-- a row is chosen by a search that keeps columns and diagonals apart, each full choice tried by the puzzle's own check
-- on the board as it would stand (put back after); the switches chosen are then turned on by their hotspots.
local function queensBoard(c)
    local p = backing(c.made)
    if type(p) ~= "table" or type(rawget(p, "board")) ~= "table" or type(rawget(p, "CheckSolution")) ~= "function" or rawget(p, "numValvesOn") == nil then return nil end
    local row = p.board[1]
    if type(row) ~= "table" or type(row[1]) ~= "table" or row[1].nav == nil then return nil end
    return p
end
A.kinds[#A.kinds + 1] = {
    name = "switches turned on so that none is in line with another",
    fits = function(c) return queensBoard(c) ~= nil end,
    solve = function(c)
        local p = queensBoard(c)
        local R = #p.board
        local col = {}
        local function check()
            local was, count = {}, p.numValvesOn
            for r, row in ipairs(p.board) do
                for k, v in ipairs(row) do was[v] = v.active v.active = (col[r] == k) end
            end
            p.numValvesOn = R
            local ok, yes = pcall(p.CheckSolution, p)
            for v, a in pairs(was) do v.active = a end
            p.numValvesOn = count
            return ok and yes
        end
        local tries = 0
        local function go(r)
            tries = tries + 1
            A.breathe(500)
            if tries > 200000 then return false end
            if r > R then return check() end
            for k = 1, #p.board[r] do
                local fine = true
                for q = 1, r - 1 do
                    if col[q] == k or math.abs(col[q] - k) == r - q then fine = false end
                end
                if fine then
                    col[r] = k
                    if go(r + 1) then return true end
                    col[r] = nil
                end
            end
            return false
        end
        if not go(1) then return "stuck no choice passes the puzzle's check" end
        for r, row in ipairs(p.board) do
            for k, v in ipairs(row) do
                if (col[r] == k) ~= (v.active and true or false) then
                    A.pressFree(v.nav, "switch " .. r .. "," .. k)
                    A.wait(150)
                end
            end
        end
        A.wait(1500)
    end,
}

-- ── pieces taken from a tray and set in their places (bays and places) ──
-- The puzzle keeps a tray of bays and a row of places, each holding the number of the piece in it (0 for none) with a
-- hotspot to take it up and one to set the piece in hand down, the piece in hand, and its own check (CheckSolution:
-- each place holds its piece, the one its table's order names or its own number). The wanted board is tried by the
-- puzzle's own check first (set as it would stand, put back after); then each place is cleared to the tray where it
-- holds the wrong piece, and given its piece, taken from the tray or from another place.
local function baysOf(c)
    local p, input = backing(c.made), c.input
    if type(p) ~= "table" or type(rawget(p, "CheckSolution")) ~= "function" or rawget(p, "PieceInHand") == nil then return nil end
    local places, tray = rawget(p, "places") or rawget(p, "place"), rawget(p, "storage")
    if type(places) ~= "table" or type(tray) ~= "table" or type(places[1]) ~= "table" or type(tray[1]) ~= "table" then return nil end
    if places[1].PlaceNAV == nil or (places[1].PickupNAV or places[1].PickUpNAV) == nil or tray[1].PickupNAV == nil or tray[1].ReturnNAV == nil then return nil end
    return p, input, places, tray
end
A.kinds[#A.kinds + 1] = {
    name = "pieces taken from a tray and set in their places",
    fits = function(c) return baysOf(c) ~= nil end,
    solve = function(c)
        local p, input, places, tray = baysOf(c)
        local order = type(input) == "table" and input.correctOrder
        local function want(i) return order and order[i] or i end
        local was = {}
        for i, pl in ipairs(places) do was[i] = pl.piece pl.piece = want(i) end
        local ok, yes = pcall(p.CheckSolution, p)
        for i, pl in ipairs(places) do pl.piece = was[i] end
        if not (ok and yes) then return "stuck the wanted board does not pass the puzzle's check" end
        local function take(pl) return pl.PickupNAV or pl.PickUpNAV end
        local function held(n) return A.until_(function() return p.PieceInHand == n end, 3000) end
        for i, pl in ipairs(places) do
            local w = want(i)
            if pl.piece ~= w then
                if pl.piece > 0 then
                    local old = pl.piece
                    A.pressFree(take(pl), "take up " .. old)
                    if not held(old) then return "stuck piece " .. old .. " was not taken up" end
                    local bay
                    for _, b in ipairs(tray) do if b.piece == 0 then bay = b break end end
                    if not bay then return "stuck no empty bay" end
                    A.pressFree(bay.ReturnNAV, "return " .. old)
                    if not held(0) then return "stuck piece " .. old .. " was not put back" end
                end
                local from
                for _, b in ipairs(tray) do if b.piece == w then from = b end end
                if not from then for _, q in ipairs(places) do if q ~= pl and q.piece == w then from = q end end end
                if not from then return "stuck piece " .. w .. " is nowhere" end
                A.pressFree(take(from), "take " .. w)
                if not held(w) then return "stuck piece " .. w .. " was not taken" end
                A.pressFree(pl.PlaceNAV, "set " .. w)
                if not held(0) then return "stuck piece " .. w .. " was not set" end
            end
        end
        A.wait(1500)
    end,
}

-- ── a route along paths that collects letters in order (a letter route) ──
-- The puzzle's game state keeps a grid of tiles (each with the ways out it has, `PathTraversed`, each true once
-- gone along, and the letter on it with the way it must be passed), where the route is now, where it ends, and the
-- letters collected; its table gives the word the letters must spell. A move goes from the route's crossing along a
-- way not yet taken, on through tiles with one way left, collecting each letter passed its way, until the next crossing
-- or an end, where the word is judged. The ways the game offers are those its own test passes (a way not taken that
-- leads on to a crossing or the end). The route is found by a search over the moves on a copy of the tiles, by those
-- rules, keeping only routes whose letters begin the word; each move is played by the arrow key of its way.
local function letterRoute(c)
    local input = c.input
    if type(input) ~= "table" or type(input.solution) ~= "table" or type(input.solution.solutionString) ~= "string" or type(input.levels) ~= "table" then return nil end
    local gs = findTable(c.made, 6, function(t)
        return type(rawget(t, "TestPathValidity")) == "function" and type(rawget(t, "GetCollectedLetters")) == "function" and type(rawget(t, "Unmove")) == "function"
    end)
    if not gs then return nil end
    local data = upvalueOf(gs.GetCollectedLetters, "data")
    if type(data) ~= "table" or not data.grid then return nil end
    return gs, data, input
end
A.kinds[#A.kinds + 1] = {
    name = "a route along paths that collects letters in order",
    fits = function(c) return letterRoute(c) ~= nil end,
    won = function(c)
        local ok, st = pcall(function() return c.made.state end)
        if ok and st == "Won" then return true, "the game's actor won" end
        return false
    end,
    solve = function(c)
        local gs, data, input = letterRoute(c)
        local word = input.solution.solutionString
        local env = getfenv(gs.TestPathValidity)
        local Opp, Vec = env.OppositeDirection, env.GetDirectionVector
        A.until_(function() return c.made.state == "WaitingForInput" end, 15000)
        local tiles = {}
        local function k(x, y) return x .. "," .. y end
        for pos, t in data.grid:TileIterator() do
            if type(t) == "table" and type(t.PathTraversed) == "table" then
                local pt = {}
                for d, v in pairs(t.PathTraversed) do pt[d] = v end
                tiles[k(pos.x, pos.y)] = { pt = pt, letter = t.letter }
            end
        end
        local endX, endY = data.endingPos.x, data.endingPos.y
        local letters = {}
        for _, l in ipairs(data.collectedLetters or {}) do letters[#letters + 1] = l.letter end
        local log = {}
        local function set(pt, d, v) log[#log + 1] = { pt, d, pt[d] } pt[d] = v end
        local function undoTo(n, nl)
            while #log > n do local e = table.remove(log) e[1][e[2]] = e[3] end
            while #letters > nl do table.remove(letters) end
        end
        local function step(x, y, d)
            local t = tiles[k(x, y)]
            if not t then return "none" end
            set(t.pt, d, true)
            if t.letter and t.letter.color and (t.letter.nudgeDir == nil or t.letter.nudgeDir == d) then letters[#letters + 1] = t.letter.letter end
            local v = Vec(d)
            local nx, ny = x + v.x, y + v.y
            local n = tiles[k(nx, ny)]
            if not n then
                if nx == endX and ny == endY then return "end", nx, ny end
                return "none"
            end
            set(n.pt, Opp(d), true)
            if n.letter and n.letter.color and n.letter.nudgeDir == Opp(d) then letters[#letters + 1] = n.letter.letter end
            local free, last = 0, nil
            for dd, open in pairs(n.pt) do if open == false then free, last = free + 1, dd end end
            if free == 0 then return "end", nx, ny end
            if free == 1 then return step(nx, ny, last) end
            return "at", nx, ny
        end
        local function open(t, d) return t and t.pt[d] ~= nil and t.pt[d] ~= true end
        local function test(x, y, d, seen)
            if not open(tiles[k(x, y)], d) then return false end
            local v = Vec(d)
            local nx, ny = x + v.x, y + v.y
            if nx == endX and ny == endY then return true end
            local n = tiles[k(nx, ny)]
            if not open(n, Opp(d)) then return false end
            if seen[k(nx, ny)] then return false end
            seen[k(nx, ny)] = true
            local ways = {}
            for dd, o in pairs(n.pt) do if o == false then ways[#ways + 1] = dd end end
            if #ways <= 1 then return false end
            if #ways == 2 then return test(nx, ny, ways[1] ~= Opp(d) and ways[1] or ways[2], seen) end
            return true
        end
        local function prefix()
            for i, l in ipairs(letters) do if word:sub(i, i) ~= l then return false end end
            return true
        end
        local route = {}
        local tries = 0
        local function go(x, y)
            tries = tries + 1
            A.breathe(1000)
            if tries > 300000 then return false end
            for _, d in ipairs({ "North", "East", "South", "West" }) do
                if test(x, y, d, {}) then
                    local n, nl = #log, #letters
                    local how, nx, ny = step(x, y, d)
                    route[#route + 1] = d
                    if prefix() then
                        if how == "end" and #letters == #word then return true end
                        if how == "at" and go(nx, ny) then return true end
                    end
                    route[#route] = nil
                    undoTo(n, nl)
                end
            end
            return false
        end
        local cur = data.currentPos
        if not go(cur.x, cur.y) then return "stuck no route spells the word" end
        local KEYS = { North = 38, East = 39, South = 40, West = 37 }
        for _, d in ipairs(route) do
            if not A.until_(function() return c.made.state == "WaitingForInput" end, 15000) then return "stuck the route took no move" end
            A.wait(200)
            A.key(KEYS[d])
            A.wait(300)
            A.until_(function() return c.made.state ~= "Traversing" end, 20000)
        end
        A.until_(function() return c.made.state == "Won" end, 20000)
    end,
}

-- ── stones moved along the links between sections (stones on linked sections) ──
-- The puzzle's model keeps its sections (each its faction, whether it has an eye, the sections it is linked to, the
-- section whose stone must be of the moving stone's faction, `joins`, and the stone on it), its stones (each its
-- faction) and its solutions (each the stones that must lie on eyes); a stone moves from the section chosen to a free
-- section linked to it, under the joins rule. A solution holds when every stone lies on a section of its faction, the
-- solution's stones on eyes and the rest off them. The moves are found by a search over where the stones lie (stones
-- alike under the rule counted alike), and each is played on the view's own hotspots: the stone's section, then the
-- section it goes to.
local function stonesOf(c)
    local input = c.input
    if type(input) ~= "table" or type(input.sections) ~= "table" or type(input.stones) ~= "table" or type(input.solutions) ~= "table" then return nil end
    local model, hs = nil, {}
    for _, st in ipairs(A.streamList and A.streamList() or {}) do
        for _, rec in ipairs(st.records or {}) do
            local r = backing(rec)
            if type(r) == "table" and type(r.OnDone) == "function" then
                local vm = upvalueOf(r.OnDone, "sectionVM")
                local view = upvalueOf(r.OnDone, "viewModel")
                if vm ~= nil and view ~= nil then
                    model = view
                    local ok, id = pcall(function() return vm.id end)
                    if ok and id ~= nil then hs[id] = rec end
                end
            end
        end
    end
    if not model or not next(hs) then return nil end
    return input, model, hs
end
A.kinds[#A.kinds + 1] = {
    name = "stones moved along the links between sections",
    fits = function(c) return stonesOf(c) ~= nil end,
    solve = function(c)
        local input, model, hs = stonesOf(c)
        local sol
        for _, s in ipairs(input.solutions) do if s.active then sol = s break end end
        if not sol then return "stuck no solution is active" end
        local ids = {}
        for id in pairs(input.sections) do ids[#ids + 1] = id end
        A.sortBy(ids, function(a, b) return a < b end)
        local at = {}
        for i, id in ipairs(ids) do at[id] = i end
        local kindOf = {}
        for sid, s in pairs(input.stones) do kindOf[sid] = tostring(s.faction) .. ":" .. (sol.conditions[sid] ~= nil and "e" or "-") end
        local start = {}
        for i, id in ipairs(ids) do
            local ok, st = pcall(function() return model.sections[id].occupyingStone end)
            start[i] = ok and st or false
        end
        local function key(occ)
            local s = {}
            for i = 1, #ids do s[i] = occ[i] and kindOf[occ[i]] or "." end
            return table.concat(s, "|")
        end
        local function faction(sid) return input.stones[sid].faction end
        local function lit(occ, to, from)
            if to == from or occ[at[to]] then return false end
            local sec = input.sections[to]
            local linked = false
            for _, l in ipairs(sec.links or {}) do if l == from then linked = true end end
            if not linked then return false end
            if sec.joins ~= nil then
                local a, j = occ[at[from]], occ[at[sec.joins]]
                if a and j and faction(a) ~= faction(j) then return false end
            end
            return true
        end
        local function solved(occ)
            for i, id in ipairs(ids) do
                local sid = occ[i]
                if sid then
                    local sec = input.sections[id]
                    if faction(sid) ~= sec.faction then return false end
                    if (sol.conditions[sid] ~= nil) ~= (sec.eye and true or false) then return false end
                end
            end
            return true
        end
        -- (Searched best first: the stones not yet where a solution wants them, weighted, plus the moves made.)
        local function misplaced(occ)
            local n = 0
            for i, id in ipairs(ids) do
                local sid = occ[i]
                if sid then
                    local sec = input.sections[id]
                    if faction(sid) ~= sec.faction or (sol.conditions[sid] ~= nil) ~= (sec.eye and true or false) then n = n + 1 end
                end
            end
            return n
        end
        local heap = {}
        local function push(item)
            heap[#heap + 1] = item
            local i = #heap
            while i > 1 do
                local up = math.floor(i / 2)
                if heap[up].f <= heap[i].f then break end
                heap[up], heap[i] = heap[i], heap[up]
                i = up
            end
        end
        local function pop()
            local top, last = heap[1], table.remove(heap)
            if #heap > 0 then
                heap[1] = last
                local i = 1
                while true do
                    local l, r, m = i * 2, i * 2 + 1, i
                    if heap[l] and heap[l].f < heap[m].f then m = l end
                    if heap[r] and heap[r].f < heap[m].f then m = r end
                    if m == i then break end
                    heap[m], heap[i] = heap[i], heap[m]
                    i = m
                end
            end
            return top
        end
        local queue = { push = function(_, x) x.f = (x.g or 0) + 8 * misplaced(x.occ) push(x) end }
        queue:push({ occ = start, g = 0 })
        local seen = { [key(start)] = true }
        local found
        local count = 0
        while #heap > 0 and count < 1000000 do
            local node = pop()
            count = count + 1
            A.breathe(500)
            if solved(node.occ) then found = node break end
            for _, from in ipairs(ids) do
                if node.occ[at[from]] then
                    for _, to in ipairs(ids) do
                        if lit(node.occ, to, from) then
                            local nocc = {}
                            for i = 1, #ids do nocc[i] = node.occ[i] end
                            nocc[at[to]], nocc[at[from]] = nocc[at[from]], false
                            local k = key(nocc)
                            if not seen[k] then
                                seen[k] = true
                                queue:push({ occ = nocc, prev = node, from = from, to = to, g = node.g + 1 })
                            end
                        end
                    end
                end
            end
        end
        if not found then return "stuck no moves bring the stones to a solution (" .. count .. " states, " .. #heap .. " left, " .. misplaced(start) .. " misplaced at first)" end
        local moves = {}
        while found.prev do table.insert(moves, 1, found) found = found.prev end
        local function idle() local ok, a = pcall(function() return model.masterEnabled and not model.isAnimating end) return ok and a end
        local anyHs = hs[ids[1]]
        for _, m in ipairs(moves) do
            A.until_(idle, 10000)
            local active = upvalueOf(backing(anyHs).OnDone, "activeSection")
            if active ~= m.from then
                A.pressFree(hs[m.from], "section " .. tostring(m.from))
                A.wait(150)
                A.until_(idle, 5000)
            end
            A.pressFree(hs[m.to], "section " .. tostring(m.to))
            A.wait(300)
            A.until_(idle, 10000)
        end
        A.wait(1500)
    end,
}

-- ── the state play brings: flags the puzzle's table names by text ──
-- (A flag the scene's script names only as text, handed to its puzzle to read (a flag the puzzle requires), is a
-- name the scripts read too: one whose name says it is something learned on the way is set as the others are.)
local LEARNED_HEADS = { Got = true, Saw = true, Met = true, Heard = true, Said = true, Took = true, Read = true, Talked = true,
                        Found = true, Know = true, Knows = true, Learned = true, Has = true, Have = true, Asked = true, Seen = true }
local learnedBefore = A.learned
function A.learned(scene, kind, wide)
    local out = learnedBefore(scene, kind, wide)
    if type(Flags) ~= "table" then return out end
    local have = {}
    for _, f in ipairs(out) do have[f] = true end
    local ok, code = pcall(krol.data, scene or "")
    if not ok or type(code) ~= "string" then return out end
    local sets = {}
    local _, w = A.scriptFlags(scene or "")
    for f in pairs(w or {}) do sets[f] = true end
    for word in code:gmatch("[%a_][%w_]+") do
        local head = word:match("^(%a+)_")
        local low, left = word:lower(), false
        for _, x in ipairs({ "fail", "lost", "lose", "reset", "debug", "cheat", "egg", "wrong", "over" }) do if low:find(x, 1, true) then left = true end end
        if head and LEARNED_HEADS[head] and not left and not have[word] and not sets[word] and rawget(Flags, word) == false then
            have[word] = true
            out[#out + 1] = word
        end
    end
    return out
end

-- ── a board game of captures against the computer: the move chosen two turns ahead ──
-- (The board kind's choice of move, looking further: each move of the player's is tried with the computer's answer
-- as it plays (the move that takes the most), then each move the player has after it, and the rest of the game
-- played out so; the move whose best line leaves the player the most over the computer is chosen. A move from the
-- edge (where the player holds nothing next to a free tile) is tried once for each region of one color.)
function A.captureChoice(g, me, other)
    local W, H = g.size.x, g.size.y
    local owner, color = {}, {}
    for y = 1, H do
        for x = 1, W do
            local d = g:Retrieve(x, y)
            owner[y * 1000 + x] = d and d.player
            color[y * 1000 + x] = d and d.baseColor
        end
    end
    local keys = {}
    for y = 1, H do for x = 1, W do keys[#keys + 1] = y * 1000 + x end end
    local function free(k) return owner[k] == nil and color[k] ~= nil end
    local nearOf = {}
    for _, k in ipairs(keys) do
        local x, y = k % 1000, math.floor(k / 1000)
        local out = {}
        if x > 1 then out[#out + 1] = k - 1 end
        if y > 1 then out[#out + 1] = k - 1000 end
        if x < W then out[#out + 1] = k + 1 end
        if y < H then out[#out + 1] = k + 1000 end
        nearOf[k] = out
    end
    local function moves(P)
        local hot, list = {}, {}
        for _, k in ipairs(keys) do
            if free(k) then
                for _, n in ipairs(nearOf[k]) do
                    if owner[n] == P then
                        local c = color[k]
                        if not hot[c] then hot[c] = {} list[#list + 1] = c end
                        table.insert(hot[c], k)
                        break
                    end
                end
            end
        end
        local out = {}
        for _, c in ipairs(list) do out[#out + 1] = hot[c] end
        if #out == 0 then
            local seen = {}
            for _, k in ipairs(keys) do
                local x, y = k % 1000, math.floor(k / 1000)
                if free(k) and not seen[k] and (x == 1 or y == 1 or x == W or y == H) then
                    out[#out + 1] = { k }
                    local queue, i = { k }, 1
                    seen[k] = true
                    while queue[i] do
                        for _, n in ipairs(nearOf[queue[i]]) do
                            if free(n) and not seen[n] and color[n] == color[k] then seen[n] = true queue[#queue + 1] = n end
                        end
                        i = i + 1
                    end
                end
            end
        end
        return out
    end
    local function take(P, starts)
        local got, queue = {}, {}
        local c = color[starts[1]]
        for _, k in ipairs(starts) do if free(k) and color[k] == c then owner[k] = P got[#got + 1] = k queue[#queue + 1] = k end end
        local i = 1
        while queue[i] do
            for _, n in ipairs(nearOf[queue[i]]) do
                if free(n) and color[n] == c then owner[n] = P got[#got + 1] = n queue[#queue + 1] = n end
            end
            i = i + 1
        end
        return got
    end
    local function undo(got) for _, k in ipairs(got) do owner[k] = nil end end
    local function greedy(P)
        local bestM, bestN
        for _, m in ipairs(moves(P)) do
            local g2 = take(P, m)
            if not bestN or #g2 > bestN then bestM, bestN = m, #g2 end
            undo(g2)
        end
        return bestM
    end
    -- (One turn of `P` as the computer plays, the turn passing back where a side has no move: the tiles taken, and
    -- the side to move after.)
    local function turnOf(P)
        local m = greedy(P)
        local Q = P == me and other or me
        if not m then return nil, Q end
        return take(P, m), Q
    end
    local function playOut(turn)
        local done, margin = {}, 0
        local passes = 0
        for _ = 1, W * H do
            A.breathe(300)
            local got, nextP = turnOf(turn)
            if got then
                done[#done + 1] = got
                margin = margin + (turn == me and #got or -#got)
                passes = 0
            else
                passes = passes + 1
                if passes >= 2 then break end
            end
            turn = nextP
        end
        for i = #done, 1, -1 do undo(done[i]) end
        return margin
    end
    -- (The player's move `m`, the computer's answer, then the player's best follow (to `depth` more moves of the
    -- player's) and the rest played out: the margin.)
    local function line(m, depth)
        local got = take(me, m)
        local margin = #got
        local reply = turnOf(other)
        if reply then margin = margin - #reply end
        local rest
        if depth > 0 then
            local mine = moves(me)
            if #mine == 0 then
                rest = playOut(other)
            else
                for _, m2 in ipairs(mine) do
                    local v = line(m2, depth - 1)
                    if not rest or v > rest then rest = v end
                end
            end
        else
            rest = playOut(me)
        end
        if reply then undo(reply) end
        undo(got)
        return margin + rest
    end
    local mine = moves(me)
    local depth = #mine > 12 and 0 or 1
    local best, bestScore, bestTake
    for _, m in ipairs(mine) do
        local got = take(me, m)
        local n = #got
        undo(got)
        local score = line(m, depth)
        if not best or score > bestScore or (score == bestScore and n > bestTake) then best, bestScore, bestTake = m[1], score, n end
    end
    if not best then return nil end
    return Point:New(best % 1000, math.floor(best / 1000))
end

-- ── a scene's script included by the scenes that go there ──
-- (A puzzle's script that is not a scene of its own (it makes no summary) but is included by scenes that are: the
-- first of those scenes is gone to, as play goes there, and the state the puzzle's own script asks for is set once
-- the way in is begun.)
local function makesSummary(name)
    local w = A.words(name or "")
    return w.Summary and true or false
end
local function includers(name)
    local up, out = string.upper(name or ""), {}
    local byUp = A.scriptsByUpper or {}
    for key, n in pairs(byUp) do
        if key ~= up and makesSummary(n) then
            local ok, code = pcall(krol.data, n)
            if ok and type(code) == "string" and code:upper():find(up, 1, true) then out[#out + 1] = n end
        end
    end
    A.sortBy(out, function(a, b) return a < b end)
    return out
end
local beginIncluded = krol_puzzle_begin
function krol_puzzle_begin(scene, flags, maker, kind, wide)
    if scene and not makesSummary(scene) then
        local ways = includers(scene)
        if #ways > 0 then
            local said = beginIncluded(ways[1], flags, maker, kind, wide)
            A.setCounts(scene, kind)
            for _, f in ipairs(A.learned(scene, kind, wide)) do
                if A.storeOf[f] == "Brain" then A.brainSet(f)
                elseif A.storeOf[f] and A.storeOf[f] ~= "Flags" then
                    local s = rawget(_G, A.storeOf[f]) if type(s) == "table" then s[f] = true end
                elseif type(Flags) == "table" then Flags[f] = true end
            end
            return said .. "; by way of " .. ways[1]
        end
    end
    return beginIncluded(scene, flags, maker, kind, wide)
end

-- ── pieces of triangles and squares fitted to cover a shape on a grid (tangrams) ──
-- The puzzle keeps its pieces, each with a grid of its own whose tiles hold the quarters of a square it covers (l,
-- t, r, b: a half square is two quarters), its own rules for turning (Rotate, which turns the piece's grid as well,
-- and flips it where the piece may be flipped), for snapping where it is held (TrySnap: the piece's top left on a
-- tile's, its quarters on free quarters of the main grid) and for being let go. The main grid holds the quarters
-- that are taken; the shape to cover is a grid of the same form (the quarters a solve must fill). Each piece's
-- turnings are read by turning it with its own rule and turning it back; the shape's free quarters are covered
-- exactly by the pieces by a search; each piece is then taken up, turned by right clicks as often as its turning
-- needs and let go where its top left lies on its tile's.
local SIDES = { "l", "t", "r", "b" }
local function tangramPieces(c)
    local pieces, seen = {}, {}
    A.reach(c.made, 12, function(x)
        if type(x) == "table" and not seen[x] and type(rawget(x, "TrySnap")) == "function" and type(rawget(x, "Rotate")) == "function"
           and type(rawget(x, "FillMainGrid")) == "function" and type(rawget(x, "grid")) == "table" and rawget(x, "pickHS") ~= nil
           and rawget(x, "xform") ~= nil then
            seen[x] = true
            pieces[#pieces + 1] = x
        end
    end)
    if #pieces < 2 then return nil end
    local main = upvalueOf(pieces[1].TrySnap, "mainGrid")
    if not main then return nil end
    local goals = {}
    for _, pc in ipairs(pieces) do
        for _, fn in ipairs({ pc.OnLoseFocus, pc.MoveTo }) do
            local w = upvalueOf(fn, "winGrid")
            if w then goals[1] = w end
        end
    end
    if #goals == 0 then
        A.reach(pieces[1], 4, function(x)
            if type(x) == "function" then
                local s = upvalueOf(x, "solutionGrids")
                if type(s) == "table" then
                    for _, g in pairs(s) do goals[#goals + 1] = g end
                    return true
                end
            end
        end)
    end
    if #goals == 0 then return nil end
    A.sortBy(pieces, function(a, b) return tostring(a.id) < tostring(b.id) end)
    return pieces, main, goals
end
local function quarters(g)
    local out = {}
    for idx, tile in g:TileIterator() do
        for s, side in ipairs(SIDES) do
            if tile[side] then out[#out + 1] = { x = idx.x, y = idx.y, s = s, v = tile[side] } end
        end
    end
    return out
end
-- (Each turning of a piece: its quarters by place on its own grid, and its grid's size, the piece turned back after.)
local function turnings(pc)
    local xf = pc.xform
    local keep = { angle = xf.angle, scale = xf.scale, focus = xf.focus, snapToGrid = xf.snapToGrid, position = xf.position,
                   snap = pc.snapTileIdx, rot = pc.rotationIdx }
    local function sig()
        local q = quarters(pc.grid)
        local parts = {}
        for _, t in ipairs(q) do parts[#parts + 1] = t.x .. "," .. t.y .. "," .. t.s end
        return table.concat(parts, ";") .. "|" .. pc.grid.size.x .. "," .. pc.grid.size.y
    end
    local out, first = {}, nil
    for k = 0, 8 do
        local s = sig()
        local ang = tostring(math.floor((xf.angle or 0) * 1000 + 0.5)) .. tostring(xf.scale and xf.scale.x)
        if k == 0 then first = s .. ang elseif s .. ang == first then break end
        out[#out + 1] = { turns = k, cells = quarters(pc.grid), w = pc.grid.size.x, h = pc.grid.size.y }
        pcall(pc.Rotate, pc)
        pcall(xf.FinishBlend, xf)
    end
    pcall(xf.FinishBlend, xf)
    xf.angle, xf.scale, xf.focus, xf.snapToGrid, xf.position = keep.angle, keep.scale, keep.focus, keep.snapToGrid, keep.position
    pc.snapTileIdx = keep.snap
    return out
end
-- (The free quarters of a shape covered exactly by the pieces: for each piece the turning and the tile its top left
-- goes on, or nil.)
local function coverShape(pieces, main, goal)
    local taken, need = {}, {}
    local function key(x, y, s) return (y * 100 + x) * 4 + s end
    for _, q in ipairs(quarters(main)) do taken[key(q.x, q.y, q.s)] = q.v end
    local needList = {}
    for _, q in ipairs(quarters(goal)) do
        local k = key(q.x, q.y, q.s)
        if not taken[k] then need[k] = true needList[#needList + 1] = k end
    end
    -- (The places of each piece's turnings on the shape: each covering only needed quarters.)
    local places = {}
    local W, H = main.size.x, main.size.y
    local onPiece = {}
    for pi, pc in ipairs(pieces) do
        onPiece[pi] = {}
        if pc.onGrid then return nil, "a piece is on the grid already" end
        for _, t in ipairs(turnings(pc)) do
            for sy = 1, H - t.h + 1 do
                for sx = 1, W - t.w + 1 do
                    local cells, ok = {}, true
                    for _, q in ipairs(t.cells) do
                        local k = key(sx + q.x - 1, sy + q.y - 1, q.s)
                        if not need[k] then ok = false break end
                        cells[#cells + 1] = k
                    end
                    if ok and #cells > 0 then
                        local pl = { piece = pi, turns = t.turns, x = sx, y = sy, cells = cells }
                        places[#places + 1] = pl
                        for _, k in ipairs(cells) do onPiece[pi][k] = true end
                    end
                end
            end
            A.breathe(20)
        end
    end
    local byCell = {}
    for _, pl in ipairs(places) do
        for _, k in ipairs(pl.cells) do byCell[k] = byCell[k] or {} table.insert(byCell[k], pl) end
    end
    local covered, used, chosen = {}, {}, {}
    local tries = 0
    local function go(left)
        tries = tries + 1
        A.breathe(3000)
        if tries > 500000 then return false end
        if left == 0 then return true end
        local best, bestN
        for _, k in ipairs(needList) do
            if not covered[k] then
                local n = 0
                for _, pl in ipairs(byCell[k] or {}) do
                    if not used[pl.piece] then
                        local free = true
                        for _, k2 in ipairs(pl.cells) do if covered[k2] then free = false break end end
                        if free then n = n + 1 end
                    end
                end
                if not best or n < bestN then best, bestN = k, n end
                if n == 0 then return false end
            end
        end
        for _, pl in ipairs(byCell[best] or {}) do
            if not used[pl.piece] then
                local free = true
                for _, k2 in ipairs(pl.cells) do if covered[k2] then free = false break end end
                if free then
                    used[pl.piece] = true
                    for _, k2 in ipairs(pl.cells) do covered[k2] = true end
                    chosen[#chosen + 1] = pl
                    if go(left - #pl.cells) then return true end
                    chosen[#chosen] = nil
                    for _, k2 in ipairs(pl.cells) do covered[k2] = nil end
                    used[pl.piece] = nil
                end
            end
        end
        return false
    end
    if go(#needList) then return chosen end
    return nil, "no cover of the shape by the pieces (" .. #needList .. " quarters, " .. #places .. " places)"
end
A.kinds[#A.kinds + 1] = {
    name = "pieces fitted to cover a shape on a grid",
    fits = function(c) return tangramPieces(c) ~= nil end,
    solve = function(c)
        local pieces, main, goals = tangramPieces(c)
        local plan, why
        for _, g in ipairs(goals) do
            plan, why = coverShape(pieces, main, g)
            if plan then break end
        end
        if not plan then return "stuck " .. tostring(why) end
        local group = findTable(c.made, 12, function(t)
            return type(rawget(t, "GetFocused")) == "function" and type(rawget(t, "FocusOnID")) == "function"
        end)
        if not group then return "stuck no group of pieces that holds the one taken up" end
        local function held() return group:GetFocused() end
        for _, pl in ipairs(plan) do
            local pc = pieces[pl.piece]
            A.until_(function() return held() == nil end, 3000)
            A.pressFree(pc.pickHS, "piece " .. tostring(pc.id))
            if not A.until_(function() return held() == pc end, 3000) then
                local h = held()
                return "stuck piece " .. tostring(pc.id) .. " was not taken up (held: " .. tostring(h and h.id) .. ")"
            end
            local p0 = pc.xform.position
            local hx, hy = A.toScreen(nil, p0.x, p0.y)
            for _ = 1, pl.turns do
                coroutine.yield(string.format("rclick %d %d", hx, hy))
                A.wait(100)
            end
            A.wait(800)
            pcall(pc.xform.FinishBlend, pc.xform)
            -- (Where the piece's top left lies for where it is held: its own transform, read as it is now.)
            local lt = pc.ovl.onScreen:Transform(pc.xform.blendedTransform)
            local snap, pos = pc.xform.snapToGrid, pc.xform.position
            local ox, oy = lt.x - snap.x - pos.x, lt.y - snap.y - pos.y
            local area = main:Tile2Area(Point:New(pl.x, pl.y))
            local tx, ty = area.left - ox, area.top - oy
            A.click(tx, ty)
            A.wait(400)
            if not pc.onGrid then
                return string.format("stuck piece %s did not snap at its tile %d,%d (let go at %.1f,%.1f, its top left %.1f,%.1f from where it is held)",
                    tostring(pc.id), pl.x, pl.y, tx, ty, ox, oy)
            end
        end
        A.wait(1500)
    end,
}

-- ── pieces of a network turned until power reaches every light (a power network) ──
-- The puzzle keeps its pieces by column and row, each with its ways out (left, up, right, down), whether it is a
-- source of power, a light or locked, and its own rules: a piece turned a quarter clockwise at a click on it
-- (RotatePiece), power carried from each source along ways that meet (PowerNeighbors), and its check that every light
-- is powered. The turnings are found by a search in which each way out meets a way of its neighbor or is closed where
-- none can be (the network joined), a solution kept only when the script's own rule powers every light from it; each
-- piece is then clicked as often as its turning needs. (Where no such network is closed at the board's edge and its
-- gaps, ways out there are let be.)
local function networkOf(c)
    local p, input = backing(c.made), c.input
    if type(p) ~= "table" or type(rawget(p, "DATA")) ~= "table" or type(rawget(p, "GUI")) ~= "table" then return nil end
    if type(p.RotatePiece) ~= "function" or type(p.PowerNeighbors) ~= "function" or type(p.CheckSolution) ~= "function" then return nil end
    local pieces = p.DATA.pieces
    if type(pieces) ~= "table" or type(pieces[1]) ~= "table" or type(pieces[1][1]) ~= "table" or type(pieces[1][1].paths) ~= "table" then return nil end
    local area = type(input) == "table" and type(input.DATA) == "table" and input.DATA.playArea
    if not area or not area.left or not p.GUI.tileSize then return nil end
    return p, pieces, area
end
A.kinds[#A.kinds + 1] = {
    name = "pieces of a network turned until power reaches every light",
    fits = function(c) return networkOf(c) ~= nil end,
    solve = function(c)
        local p, pieces, area = networkOf(c)
        local W, H = #pieces, #pieces[1]
        local step = { { -1, 0 }, { 0, -1 }, { 1, 0 }, { 0, 1 } }
        local function turned(paths, k)
            local t = { paths[1], paths[2], paths[3], paths[4] }
            for _ = 1, k do t = { t[4], t[1], t[2], t[3] } end
            return t
        end
        -- (Each piece's turnings that differ: the ways out and the clicks that give them.)
        local cand, cells = {}, {}
        for x = 1, W do
            cand[x] = {}
            for y = 1, H do
                local pc = pieces[x][y]
                local list, seen = {}, {}
                local most = (pc.locked or pc.type == " ") and 0 or 3
                for k = 0, most do
                    local t = turned(pc.paths, k)
                    local key = (t[1] and "1" or "0") .. (t[2] and "1" or "0") .. (t[3] and "1" or "0") .. (t[4] and "1" or "0")
                    if not seen[key] then seen[key] = true list[#list + 1] = { k = k, t = t } end
                end
                cand[x][y] = list
                if pc.type ~= " " then cells[#cells + 1] = { x = x, y = y } end
            end
        end
        local function open(x, y) return x >= 1 and x <= W and y >= 1 and y <= H and pieces[x][y].type ~= " " end
        local pick, loose = {}, false
        -- (A turning of a piece that fits its neighbors already chosen and the edge of the board.)
        local function fits(x, y, t)
            for d = 1, 4 do
                local nx, ny = x + step[d][1], y + step[d][2]
                if not open(nx, ny) then
                    if t[d] and not loose then return false end
                else
                    local o = pick[nx] and pick[nx][ny]
                    if o and (o.t[(d + 1) % 4 + 1] and true or false) ~= (t[d] and true or false) then return false end
                end
            end
            return true
        end
        local function powered()
            local on, queue, head = {}, {}, 1
            for x = 1, W do for y = 1, H do if pieces[x][y].power then on[x * 100 + y] = true queue[#queue + 1] = { x, y } end end end
            while queue[head] do
                local x, y = queue[head][1], queue[head][2]
                head = head + 1
                local t = pick[x][y].t
                for d = 1, 4 do
                    local nx, ny = x + step[d][1], y + step[d][2]
                    if t[d] and open(nx, ny) and not on[nx * 100 + ny] and pick[nx][ny].t[(d + 1) % 4 + 1] then
                        on[nx * 100 + ny] = true
                        queue[#queue + 1] = { nx, ny }
                    end
                end
            end
            for x = 1, W do for y = 1, H do if pieces[x][y].light and not on[x * 100 + y] then return false end end end
            return true
        end
        for x = 1, W do pick[x] = {} end
        local tries = 0
        local function go(left)
            tries = tries + 1
            A.breathe(3000)
            if tries > 400000 then return false end
            if left == 0 then return powered() end
            local best, bestList
            for _, cl in ipairs(cells) do
                if not pick[cl.x][cl.y] then
                    local ok = {}
                    for _, o in ipairs(cand[cl.x][cl.y]) do if fits(cl.x, cl.y, o.t) then ok[#ok + 1] = o end end
                    if #ok == 0 then return false end
                    if not best or #ok < #bestList then best, bestList = cl, ok end
                    if #ok == 1 then break end
                end
            end
            for _, o in ipairs(bestList) do
                pick[best.x][best.y] = o
                if go(left - 1) then return true end
                pick[best.x][best.y] = nil
            end
            return false
        end
        -- (Where no network is closed at the edges, ways out to the edge or a gap are let be.)
        if not go(#cells) then
            loose, tries = true, 0
            for x = 1, W do pick[x] = {} end
            if not go(#cells) then return "stuck no turning of the pieces joins the network and powers every light" end
        end
        local ts = p.GUI.tileSize
        for x = 1, W do
            for y = 1, H do
                local k = pick[x][y] and pick[x][y].k or 0
                for _ = 1, k do
                    A.until_(function() return not pieces[x][y].busy end, 3000)
                    A.click(area.left + (x - 0.5) * ts.x, area.top + (y - 0.5) * ts.y)
                    A.wait(66)
                end
            end
        end
        A.until_(function() for x = 1, W do for y = 1, H do if pieces[x][y].busy then return false end end end return true end, 5000)
        A.wait(1500)
    end,
}

-- ── tiles dropped on a ring of spots, each sliding along its path to where it stops (sliding discs) ──
-- The puzzle keeps a tray of spots (each holding a tile, taken up by its hotspot) and a ring of spots, each with a
-- hotspot to drop the tile in hand and the path a tile dropped there slides along (the spots it passes, the last the
-- one it stops on); a tile meeting a spot that is taken stops short and comes back to the hand, and the last tile
-- stays where it is dropped. Its check: the tiles' letters around the ring, read from any spot, spell its solution.
-- The order of drops is found by a search over the ring's spots by those rules, for a turning of the solution; each
-- tile is then taken from the tray and dropped.
local function slidingDiscs(c)
    local p, input = backing(c.made), c.input
    if type(p) ~= "table" or type(input) ~= "table" or type(input.solution) ~= "string" then return nil end
    local spots, tray, tiles = rawget(p, "Spot"), rawget(p, "traySpot"), rawget(p, "tile")
    if not A.listOf(spots, function(s) return type(s) == "table" and s.Hotspot ~= nil and type(s.blender) == "table" and s.destDisc ~= nil end) then return nil end
    if not A.listOf(tray, function(s) return type(s) == "table" and s.Hotspot ~= nil and s.curTile ~= nil end) then return nil end
    if not A.listOf(tiles, function(t) return type(t) == "table" and t.id ~= nil end) then return nil end
    if type(p.CheckSolution) ~= "function" or #spots ~= #tiles or #input.solution ~= #spots then return nil end
    return p, spots, tray, tiles, input.solution
end
A.kinds[#A.kinds + 1] = {
    name = "tiles dropped on a ring of spots, each sliding to where it stops",
    fits = function(c) return slidingDiscs(c) ~= nil end,
    solve = function(c)
        local p, spots, tray, tiles, solution = slidingDiscs(c)
        A.until_(function() return p.ready ~= false end, 60000)
        local n = #spots
        local function idle() return not p.busy and (p.tileInHand or 0) == 0 end
        local taken = false
        for _, s in ipairs(spots) do if s.curTile > 0 then taken = true end end
        if taken and p.ResetButtonHotspot then
            A.until_(idle, 10000)
            A.pressFree(p.ResetButtonHotspot, "reset")
            A.wait(500)
        end
        local paths = {}
        for i, s in ipairs(spots) do
            paths[i] = {}
            for _, b in ipairs(s.blender) do paths[i][#paths[i] + 1] = b.location end
        end
        local plan
        for r = 0, n - 1 do
            local word = solution:sub(n - r + 1) .. solution:sub(1, n - r)
            -- (Each spot's tile: the first unplaced tile of the letter the turning wants there.)
            local want, used = {}, {}
            for i = 1, n do
                local ch = word:sub(i, i)
                for t, tile in ipairs(tiles) do
                    if not used[t] and tostring(tile.id) == ch then want[i], used[t] = t, true break end
                end
            end
            local complete = true
            for i = 1, n do if not want[i] then complete = false end end
            if complete then
                local full, moves, placed = {}, {}, 0
                local function go()
                    if placed == n then return true end
                    for g = 1, n do
                        if not full[g] then
                            if placed == n - 1 then
                                full[g] = true placed = placed + 1
                                moves[#moves + 1] = { tile = want[g], drop = g }
                                return true
                            end
                            for s = 1, n do
                                local path = paths[s]
                                if not full[s] and path[#path] == g then
                                    local free = true
                                    for _, at in ipairs(path) do if full[at] then free = false end end
                                    if free then
                                        full[g] = true placed = placed + 1
                                        moves[#moves + 1] = { tile = want[g], drop = s }
                                        if go() then return true end
                                        moves[#moves] = nil
                                        full[g] = nil placed = placed - 1
                                    end
                                end
                            end
                        end
                    end
                    return false
                end
                if go() then plan = moves break end
            end
        end
        if not plan then return "stuck no order of drops brings a turning of the solution" end
        for _, m in ipairs(plan) do
            A.until_(idle, 15000)
            local from
            for _, ts in ipairs(tray) do if ts.curTile == m.tile then from = ts end end
            if not from then return "stuck tile " .. m.tile .. " is not in the tray" end
            A.pressFree(from.Hotspot, "tile " .. m.tile)
            if not A.until_(function() return p.tileInHand == m.tile end, 3000) then return "stuck tile " .. m.tile .. " was not taken up" end
            A.pressFree(spots[m.drop].Hotspot, "drop at " .. m.drop)
            A.wait(500)
        end
        A.until_(idle, 15000)
        A.wait(1500)
    end,
}

-- ── a path drawn from node to node along every link once (a path through every link) ──
-- The puzzle keeps its nodes by name, each with a hotspot and the nodes it links to, and the path drawn so far
-- (the node it is at first); a click on a linked node draws the link to it, a link already drawn not again, and its
-- check is that every link is drawn. A path through every link once from the node it starts at is found
-- by a search over the links not yet drawn, and each node of it is clicked in turn.
local function linkPath(c)
    local p = backing(c.made)
    if type(p) ~= "table" or type(rawget(p, "nodes")) ~= "table" or type(rawget(p, "chosenPath")) ~= "table" then return nil end
    if type(p.IsConnectedTo) ~= "function" or type(p.GoTo) ~= "function" or type(p.CheckSolution) ~= "function" then return nil end
    local any = false
    for _, n in pairs(p.nodes) do
        if type(n) ~= "table" or n.hotspot == nil or type(n.connections) ~= "table" then return nil end
        any = true
    end
    if not any then return nil end
    return p
end
A.kinds[#A.kinds + 1] = {
    name = "a path drawn along every link once",
    fits = function(c) return linkPath(c) ~= nil end,
    solve = function(c)
        local p = linkPath(c)
        local links, left = {}, 0
        local function key(a, b) if a < b then return a .. "\1" .. b end return b .. "\1" .. a end
        for a, n in pairs(p.nodes) do
            for _, b in pairs(n.connections) do
                local k = key(a, b)
                if not links[k] then links[k] = { a = a, b = b } left = left + 1 end
            end
        end
        local used, route = {}, { p.chosenPath[1] }
        local function go(at)
            if #route - 1 == left then return true end
            local outs = {}
            for k, l in pairs(links) do
                if not used[k] and (l.a == at or l.b == at) then outs[#outs + 1] = { k = k, to = l.a == at and l.b or l.a } end
            end
            A.sortBy(outs, function(x, y) return x.k < y.k end)
            for _, o in ipairs(outs) do
                used[o.k] = true
                route[#route + 1] = o.to
                if go(o.to) then return true end
                route[#route] = nil
                used[o.k] = nil
            end
            return false
        end
        if not go(route[1]) then return "stuck no path takes every link once from the start" end
        for i = 2, #route do
            A.until_(function() return not p.animating end, 5000)
            A.pressFree(p.nodes[route[i]].hotspot, "node " .. tostring(route[i]))
            A.wait(200)
        end
        A.until_(function() return not p.animating end, 5000)
        A.wait(1500)
    end,
}

-- ── a beam led by mirrors set in holes and turned (mirrors in holes) ──
-- The puzzle keeps a grid of fixed mirrors, walls (a wall on a tile's right side) and holes, spare mirrors in a tray
-- (each taken up by its hotspot, set in a hole by the hole's hotspot, turned a quarter by the hole's halves), and its
-- own trace of the beam from its start (`TraceLight`): through a fixed or set mirror the beam is reflected by the
-- mirror's normal, a wall on the side it meets stops it, and the puzzle is won when the beam passes the win tile going
-- the way its table names. The beam is followed by that trace on the script's own directions, and at each empty hole
-- it meets the choices are tried (left empty, or a spare mirror set to either of its two lines); the first choice of
-- holes that brings the beam to the win is played: each mirror taken from the tray, set in its hole and turned where
-- its line is not the one wanted.
local function mirrorHoles(c)
    local p, input = backing(c.made), c.input
    if type(p) ~= "table" or type(input) ~= "table" or type(rawget(p, "TraceLight")) ~= "function" or rawget(p, "MirrorInHand") == nil then return nil end
    local spares = rawget(p, "mirrors")
    if not A.listOf(spares, function(m) return type(m) == "table" and m.pickHotspot ~= nil and m.normal ~= nil end) then return nil end
    local b = input.beams
    if type(b) ~= "table" or type(b.start) ~= "table" or type(b.win) ~= "table" or type(input.tiles) ~= "table" then return nil end
    local MakeDirection = getfenv(p.TraceLight).MakeDirection
    if type(MakeDirection) ~= "function" or type(p.grid) ~= "table" then return nil end
    return p, input, spares, MakeDirection
end
A.kinds[#A.kinds + 1] = {
    name = "a beam led by mirrors set in holes and turned",
    fits = function(c) return mirrorHoles(c) ~= nil end,
    solve = function(c)
        local p, input, spares, MakeDirection = mirrorHoles(c)
        local grid, b = p.grid, input.beams
        local holes = {}
        for y = 1, grid.size.y do
            for x = 1, grid.size.x do
                local o = grid:SafeRetrieve(Point:New(x, y))
                if type(o) == "table" and o.Hotspot ~= nil and o.rotateRightMirrorHotspot ~= nil then holes[y * 1000 + x] = o end
            end
        end
        local lines = { "ne", "nw" }
        local choice, free = {}, 0
        for _, m in ipairs(spares) do if m.InTray then free = free + 1 end end
        local function objectAt(t)
            local h = holes[t.y * 1000 + t.x]
            if h then
                local ch = choice[t.y * 1000 + t.x]
                if ch and ch ~= "empty" then return { Mirror = true, RightWall = h.RightWall, normal = MakeDirection(ch) } end
                return { Mirror = false, RightWall = h.RightWall }
            end
            return grid:SafeRetrieve(t)
        end
        local winAt, winDir = b.win.index, b.win.dir
        local function trace(t, d, seen, steps)
            if steps > 400 then return false end
            local key = t.x .. "," .. t.y .. "," .. d.string
            if seen[key] then return false end
            seen[key] = true
            if t.x == winAt.x and t.y == winAt.y and d.string == winDir then return true end
            if math.floor(d.vector.x + 0.5) == 1 then
                local old = grid:SafeRetrieve(Point:New(t.x - 1, t.y))
                local h = holes[t.y * 1000 + t.x - 1]
                if h then old = h end
                if old and old.RightWall then return false end
            end
            local hk = t.y * 1000 + t.x
            if holes[hk] and choice[hk] == nil then
                local opts = { "empty" }
                if free > 0 then opts[2], opts[3] = lines[1], lines[2] end
                for _, ch in ipairs(opts) do
                    choice[hk] = ch
                    if ch ~= "empty" then free = free - 1 end
                    local copy = {}
                    for k, v in pairs(seen) do copy[k] = v end
                    copy[key] = nil
                    if trace(t, d, copy, steps) then return true end
                    if ch ~= "empty" then free = free + 1 end
                    choice[hk] = nil
                end
                return false
            end
            local obj = objectAt(t)
            local nd = MakeDirection(d.string)
            if obj then
                if obj.Mirror then
                    if obj.RightWall == true and math.floor(d.vector.x + 0.5) == -1 then return false end
                    if obj.blocksBeam then return false end
                    nd.vector = d.vector:Reflect(obj.normal.vector)
                elseif not (obj.Mirror == nil or obj.RightWall == false or (obj.RightWall == true and math.floor(d.vector.x + 0.5) ~= -1)) then
                    return false
                end
            end
            local nt = t + nd.offset
            if not grid:TileIsValid(nt) then return false end
            return trace(nt, nd, seen, steps + 1)
        end
        if not trace(b.start.index, MakeDirection(b.start.dir), {}, 0) then return "stuck no choice of mirrors in the holes brings the beam to the win" end
        local spin = input.spin and input.spin.duration or 0.5
        for hk, ch in pairs(choice) do
            if ch ~= "empty" then
                local hole = holes[hk]
                local tile = Point:New(hk % 1000, math.floor(hk / 1000))
                local m
                for _, s in ipairs(spares) do if s.InTray then m = s break end end
                if not m then return "stuck no spare mirror left in the tray" end
                A.until_(function() return p.MirrorInHand == 0 end, 3000)
                A.pressFree(m.pickHotspot, "spare mirror")
                if not A.until_(function() return p.MirrorInHand ~= 0 end, 3000) then return "stuck the spare mirror was not taken up" end
                A.pressFree(hole.Hotspot, "hole")
                if not A.until_(function() return p.MirrorInHand == 0 end, 3000) then return "stuck the mirror was not set in its hole" end
                -- (Turned a quarter while its line is not the one wanted.)
                local want = MakeDirection(ch)
                for _ = 1, 3 do
                    local n = m.normal
                    local d = MakeDirection("e")
                    local a, w = d.vector:Reflect(n.vector), d.vector:Reflect(want.vector)
                    if math.abs(a.x - w.x) < 0.01 and math.abs(a.y - w.y) < 0.01 then break end
                    local area = grid:Tile2Area(tile)
                    A.click(area.right - 8, (area.top + area.bottom) / 2)
                    A.wait(math.floor(spin * 1000) + 300)
                end
            end
        end
        A.wait(1500)
    end,
}

-- ── gears slid along rods from each rod's opening to their places (gears on rods) ──
-- The puzzle keeps its rods of places, each place with the size of gear it wants and a hotspot that slides the gear in
-- hand there from the rod's opening, and its gears, each with its size and a hotspot to take it from the bin; its own
-- rule (`CheckSlide`) says whether a gear in hand can slide from the opening to a place (the places between free and
-- each place passed roomy enough beside the gears on the rods next to it), and its start button wins once every gear
-- is in a place of its size. An order of slides that brings every binned gear to a place of its size, each slide
-- allowed by the puzzle's own rule on the board as it would stand, is found by a search; each gear is then taken from
-- the bin and slid to its place, and the start button pressed.
local function gearRods(c)
    local p = backing(c.made)
    if type(p) ~= "table" or type(rawget(p, "CheckSlide")) ~= "function" or type(rawget(p, "CheckFit")) ~= "function" then return nil end
    local spots, pieces = rawget(p, "spots"), rawget(p, "pieces")
    if type(spots) ~= "table" or not A.listOf(pieces, function(g) return type(g) == "table" and g.size ~= nil and g.idx ~= nil end) then return nil end
    if rawget(p, "StartGearsNAV") == nil then return nil end
    return p, spots, pieces
end
A.kinds[#A.kinds + 1] = {
    name = "gears slid along rods to places of their size",
    fits = function(c) return gearRods(c) ~= nil end,
    solve = function(c)
        local p, spots, pieces = gearRods(c)
        local places = {}
        for r, rod in pairs(spots) do
            if type(rod) == "table" then
                for _, s in pairs(rod) do
                    if type(s) == "table" and s.hotspot and s.nav ~= nil and s.correctSize ~= nil and s.filled == nil then places[#places + 1] = s end
                end
            end
        end
        local binned = {}
        for _, g in ipairs(pieces) do if g.bin then binned[#binned + 1] = g end end
        local function allowed(s, g)
            local keepHold, keepTime = p.holdPiece, p.animationTime
            p.holdPiece = g
            local ok, can = pcall(p.CheckSlide, s)
            p.holdPiece, p.animationTime = keepHold, keepTime
            return ok and can
        end
        local plan, usedG, done, failed = {}, {}, {}, {}
        local tries = 0
        -- (A board already met with no way on is not tried again; of gears of one size only the first left is tried.)
        local function go(n)
            tries = tries + 1
            A.breathe(500)
            if tries > 200000 then return false end
            if n == #places then return true end
            local key = {}
            for i, s in ipairs(places) do key[i] = done[s] and "1" or "0" end
            key = table.concat(key)
            if failed[key] then return false end
            for _, s in ipairs(places) do
                if not done[s] then
                    local g
                    for _, x in ipairs(binned) do if not usedG[x] and x.size == s.correctSize then g = x break end end
                    do
                        if g and allowed(s, g) then
                            done[s], usedG[g] = true, true
                            s.filled = g.idx
                            plan[#plan + 1] = { s = s, g = g }
                            if go(n + 1) then return true end
                            plan[#plan] = nil
                            s.filled = nil
                            done[s], usedG[g] = nil, nil
                        end
                    end
                end
            end
            failed[key] = true
            return false
        end
        local found = go(0)
        for _, s in ipairs(places) do s.filled = nil end
        if not found then return "stuck no order of slides brings every gear to a place of its size" end
        for _, m in ipairs(plan) do
            A.until_(function() return not p.animating and p.picked == nil end, 10000)
            A.pressFree(m.g.inBinNav, "gear " .. m.g.idx)
            if not A.until_(function() return p.picked == m.g end, 3000) then return "stuck gear " .. m.g.idx .. " was not taken up" end
            A.pressFree(m.s.nav, "its place")
            A.wait(300)
            A.until_(function() return not p.animating end, 15000)
            if m.g.PlacedSpot == nil then return "stuck gear " .. m.g.idx .. " did not slide to its place" end
        end
        A.until_(function() return not p.animating and not p.freeze end, 10000)
        A.pressFree(p.StartGearsNAV, "start")
        A.wait(2000)
    end,
}

-- ── places to click where the puzzle tells its places only by where the pointer was last moved ──
-- (A puzzle whose records take a press anywhere and work out what is under the pointer in their own frame step,
-- so that no place can be asked about beforehand: where nothing else is found to do, the middles of the
-- rectangles in the table it was made with and of its own records' places are things to do, and failing those a
-- coarse grid over the scene.)
local actionsBefore = A.actions
function A.actions(c)
    local out = actionsBefore(c)
    if #out > 0 then return out end
    local _, own = A.streamOf(c and c.made)
    local takes = false
    for _, rec in ipairs(own and own.records or {}) do
        local r = backing(rec)
        if type(r) == "table" and r.krolActive and r.kind == "Override" and (r.OnLeftDown or r.OnLeftUp or r.OnLeftClick) then takes = true end
    end
    if not takes then return out end
    local v = A.sceneView and A.sceneView() or { x = 0, y = 0, s = 1 }
    local sw, sh = krol.screen_width or 1024, krol.screen_height or 768
    local at, seen = {}, {}
    local function add(x, y)
        local key = math.floor(x / 6) .. "," .. math.floor(y / 6)
        if at[key] or #out >= 120 or x < 0 or y < 0 or x * v.s >= sw or y * v.s >= sh then return end
        at[key] = true
        out[#out + 1] = { x = math.floor(v.x + x * v.s), y = math.floor(v.y + y * v.s) }
    end
    local function rect(o)
        if type(o) ~= "table" and type(o) ~= "userdata" then return end
        local ok, l, t, r, b = pcall(function() return o.left, o.top, o.right, o.bottom end)
        if ok and type(l) == "number" and type(r) == "number" and r > l and b > t and (r - l) * v.s < sw * 0.9 then add((l + r) / 2, (t + b) / 2) end
    end
    local function walk(t, depth)
        t = backing(t)
        if type(t) ~= "table" or seen[t] or depth > 5 or (A.fixed or {})[t] then return end
        seen[t] = true
        rect(t)
        for _, x in next, t do if type(x) == "table" or type(x) == "userdata" then walk(x, depth + 1) end end
    end
    walk(c and c.input, 0)
    for _, rec in ipairs(own and own.records or {}) do
        local r = backing(rec)
        if type(r) == "table" and r.krolActive and r.visible ~= false then rect(r.onScreen) end
    end
    if #out == 0 then
        local w, h = sw / v.s, sh / v.s
        for y = 40, h - 1, 80 do for x = 40, w - 1, 80 do add(x, y) end end
    end
    return out
end

end)()
