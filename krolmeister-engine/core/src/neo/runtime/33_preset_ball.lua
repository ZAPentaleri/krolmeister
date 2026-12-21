-- Part of the Krolmeister Project (2019-2026).
-- ── presets: ball and physics ────────────────────────────────────────────────
-- Three presets on the kit's physics (the structure kind `physics`):
--   ball           a table played with a ball: pachinko, mini golf, skee-ball, paddle and bricks, air hockey. The
--                  `table` gives the defaults; every option (walls, pins, bumpers, holes and their scores, bricks,
--                  paddles, the opponent, how a shot is taken, the rules of a round) can be changed on any table.
--   drop_machine   tokens dropped from a chosen place (or a sweeping dropper) through pins and funnels into cases
--                  with scores; tokens a round, rounds, tries.
--   physics_stack  pieces dragged (or dropped one at a time) and turned until all lie still inside a box.
-- A round of a ball table is won by its goal (`score`: the target reached; `hole`: the ball sunk in a winning hole;
-- `clear`: every brick broken; `points`: the first to so many goals). A round lost (balls, lives or the match gone)
-- is a wrong try and begins again; `tries` such losses lose the puzzle. The last round won solves it.
-- The file adds the look kind `outline` (a part drawn as an unfilled box).
do
local K = R.kit

for _, e in ipairs({ "shot", "sunk", "out", "broke", "turn" }) do K.add_event(e) end

-- A part drawn as an outline of its look's color (else the theme's mark; `outline_width` points wide): a box shown,
-- not filled.
K.register("look", "outline", {
    schema = { { id = "outline_width", type = "number", default = 2, min = 1, label = "Line width (points)", help = "The width of the outline drawn (points)." } },
    draw = function(p, part, look, on, x, y, w, h)
        neo.draw.frame(x, y, w, h, look.color or R.theme.mark, tonumber(part.outline_width) or R.theme.line_thick)
    end,
})

local function num(v, d) return type(v) == "number" and v or d end
local function clamp(v, a, b) return math.max(a, math.min(b, v)) end

local function copy(v)
    if type(v) ~= "table" then return v end
    local out = {}
    for k, x in pairs(v) do out[k] = copy(x) end
    return out
end

local function xy(t, dx, dy)
    if type(t) ~= "table" then return dx, dy end
    return num(t[1] or t.x, dx), num(t[2] or t.y, dy)
end

local function rect(t, d)
    t = type(t) == "table" and t or d
    return num(t[1] or t.x, d[1]), num(t[2] or t.y, d[2]), num(t[3] or t.w, d[3]), num(t[4] or t.h, d[4])
end

-- Words shown on the readouts and the Turn button; the manifest's `texts` replace any of them.
local WORDS = {
    ball_score = "Score: {score}", ball_balls = "Balls: {left}", ball_strokes = "Strokes: {used}",
    ball_lives = "Lives: {lives}", ball_points = "You {score} : {against} Them", ball_round = "Round {round} of {rounds}",
    stack_turn = "Turn",
}

local function word(key, vars)
    local texts = R.manifest.texts
    local s = (type(texts) == "table" and texts[key]) or WORDS[key] or key
    return (tostring(s):gsub("{(%w+)}", function(k) return vars[k] ~= nil and tostring(vars[k]) or "" end))
end

-- ── the tables ──────────────────────────────────────────────────────────────
-- Each table's defaults for the options its maker leaves out.
local function pockets(x, y, w, h, scores)
    local holes, walls = {}, {}
    local cw = w / #scores
    for i, s in ipairs(scores) do
        holes[i] = { x = x + (i - 0.5) * cw, y = y + h / 2, w = cw - 4, h = h - 10, score = s }
        if i > 1 then walls[#walls + 1] = { x = x + (i - 1) * cw, y = y + h / 2, w = 6, h = h, color = "steel" } end
    end
    return holes, walls
end

local PACHINKO_HOLES, PACHINKO_WALLS = pockets(390, 560, 500, 60, { 10, 20, 50, 20, 10 })
local DROP_HOLES, DROP_WALLS = pockets(440, 560, 400, 60, { 0, 10, 30, 10 })

local TABLES = {
    pachinko = {
        bounds = { 390, 60, 500, 560 }, walls = { "left", "right", "top", "bottom" }, wall_restitution = 0.3,
        gravity = { 0, 600 }, ball = { r = 9, color = "white", restitution = 0.4, friction = 0.1 }, start = { 420, 100 },
        pin_grid = { rows = 7, cols = 9, x = 430, y = 180, dx = 50, dy = 45, r = 5, stagger = true },
        obstacles = PACHINKO_WALLS, holes = PACHINKO_HOLES, sink_speed = 0,
        shot = "aim", aim = "fixed", launch_angle = 0, power_by = "charge", charge_ms = 1000, curve = "linear", wobble = 0,
        speed_min = 150, speed_max = 650, goal = "score", shots = 10, target = 100, returns = "start",
        readouts = { "score", "balls" },
    },
    mini_golf = {
        bounds = { 340, 90, 600, 500 }, walls = { "left", "right", "top", "bottom" }, wall_restitution = 0.7,
        gravity = { 0, 0 }, ball = { r = 10, color = "white", restitution = 0.5, friction = 0.1, linear_damping = 1.2 },
        start = { 640, 520 }, obstacles = { { x = 520, y = 350, w = 160, h = 24, color = "stone" } },
        holes = { { x = 640, y = 180, r = 16, win = true, color = "black" } }, sink_speed = 300,
        shot = "aim", aim = "away", power_by = "distance", pull_max = 200, charge_ms = 1000, curve = "linear", wobble = 0,
        speed_min = 0, speed_max = 900, goal = "hole", shots = 6, returns = "stays", out_penalty = 1, stop_speed = 25,
        readouts = { "strokes" },
    },
    skee_ball = {
        bounds = { 490, 60, 300, 560 }, walls = { "left", "right", "top", "bottom" }, wall_restitution = 0.3,
        gravity = { 0, 250 }, ball = { r = 14, color = "sand", restitution = 0.2, friction = 0.2 }, start = { 640, 580 },
        holes = {
            { x = 640, y = 430, r = 40, score = 10 }, { x = 640, y = 340, r = 34, score = 20 },
            { x = 640, y = 260, r = 28, score = 30 }, { x = 640, y = 190, r = 24, score = 40 },
            { x = 640, y = 125, r = 20, score = 50 },
            { id = "hole:gutter", x = 640, y = 610, w = 300, h = 20, score = 0, sink_speed = 0, label = "" },
        },
        sink_speed = 120, shot = "aim", aim = "toward", power_by = "charge", charge_ms = 1200, curve = "pingpong", wobble = 0,
        speed_min = 200, speed_max = 800, goal = "score", shots = 9, target = 150, returns = "start",
        readouts = { "score", "balls" },
    },
    bricks = {
        bounds = { 340, 60, 600, 580 }, walls = { "left", "right", "top" }, wall_restitution = 1, gravity = { 0, 0 },
        ball = { r = 8, color = "white", restitution = 1, friction = 0, bullet = true },
        paddle = { w = 100, h = 14, y = 600, control = "pointer", key_step = 30, color = "steel" },
        brick_grid = { rows = 4, cols = 8, x = 363, y = 110, w = 64, h = 22, gap = 6, hits = 1, score = 10,
            colors = { "red", "orange", "yellow", "green" } },
        shot = "serve", ball_speed = 450, serve_angle = 25, max_angle = 60, goal = "clear", lives = 3, returns = "start",
        readouts = { "score", "lives" },
    },
    air_hockey = {
        bounds = { 440, 60, 400, 560 }, walls = { "left", "right", "top", "bottom" }, goal_gap = 160, wall_restitution = 0.9,
        gravity = { 0, 0 }, start = { 640, 340 },
        ball = { r = 16, color = "red", restitution = 0.9, friction = 0.1, linear_damping = 0.3, bullet = true },
        mallet = { r = 26, speed = 1200, color = "steel", density = 5, home = { 640, 560 } },
        opponent = { r = 26, speed = 300, color = "slate", density = 5, home = { 640, 120 } },
        holes = { { id = "goal:them", x = 640, y = 40, w = 160, h = 40, score = 1, label = "" },
                  { id = "goal:you", x = 640, y = 640, w = 160, h = 40, against = 1, label = "" } },
        sink_speed = 0, shot = "none", goal = "points", points = 3, returns = "start", readouts = { "points" },
    },
    drop_machine = {
        bounds = { 440, 60, 400, 560 }, walls = { "left", "right", "bottom" }, wall_restitution = 0.3, gravity = { 0, 600 },
        ball = { r = 12, color = "yellow", restitution = 0.3, friction = 0.1 }, drop_y = 90,
        pin_grid = { rows = 6, cols = 7, x = 470, y = 170, dx = 55, dy = 55, r = 6, stagger = true },
        obstacles = DROP_WALLS, holes = DROP_HOLES, sink_speed = 0, shot = "drop", chooser = "pointer", sweep_speed = 200,
        goal = "score", shots = 5, target = 50, returns = "start", readouts = { "score", "balls" },
    },
}
-- Options whose tables are joined field by field with the table's own.
local MERGED = { ball = true, paddle = true, mallet = true, opponent = true, pin_grid = true, brick_grid = true }

local function table_options(opts, base)
    local t = TABLES[base] or TABLES.pachinko
    local cfg = {}
    for k, v in pairs(t) do cfg[k] = copy(v) end
    for k, v in pairs(opts) do
        if MERGED[k] and type(v) == "table" and type(cfg[k]) == "table" then
            for kk, vv in pairs(v) do cfg[k][kk] = copy(vv) end
        else
            cfg[k] = copy(v)
        end
    end
    return cfg
end

-- ── the bodies of a table ───────────────────────────────────────────────────
local PARK = -3000

local function wall_set(cfg)
    local out, gap = {}, {}
    local walls = type(cfg.walls) == "table" and cfg.walls or {}
    local g = num(cfg.goal_gap, 0)
    for _, side in ipairs(walls) do
        if g > 0 and (side == "top" or side == "bottom") then gap[side] = true else out[#out + 1] = side end
    end
    return out, gap
end

-- The top and bottom walls with a gap in their middle (a goal mouth), as fixed bodies `rail:N`.
local function rails(cfg, gap, list)
    local x, y, w, h = rect(cfg.bounds, TABLES.pachinko.bounds)
    local t, g = 40, num(cfg.goal_gap, 0)
    local side_w = (w - g) / 2 + t
    for _, side in ipairs({ "top", "bottom" }) do
        if gap[side] then
            local cy = side == "top" and (y - t / 2) or (y + h + t / 2)
            list[#list + 1] = { id = "rail:" .. (#list + 1), static = true, x = x - t + side_w / 2, y = cy, w = side_w, h = t,
                restitution = num(cfg.wall_restitution, 0), friction = 0.1, color = "stone" }
            list[#list + 1] = { id = "rail:" .. (#list + 1), static = true, x = x + w + t - side_w / 2, y = cy, w = side_w, h = t,
                restitution = num(cfg.wall_restitution, 0), friction = 0.1, color = "stone" }
        end
    end
end

local function body_of(t, id, static)
    local b = copy(t)
    b.id = b.id or id
    if b.static == nil then b.static = static end
    return b
end

local function ball_bodies(cfg)
    local list = {}
    local sx, sy = xy(cfg.start, 0, 0)
    if cfg.shot == "drop" then
        local bx, _, bw = rect(cfg.bounds, TABLES.pachinko.bounds)
        sx, sy = bx + bw / 2, num(cfg.drop_y, 90)
    end
    local ball = body_of(cfg.ball or {}, "ball", false)
    ball.id, ball.shape, ball.x, ball.y = "ball", "circle", sx, sy
    ball.r = num(ball.r, 10)
    list[#list + 1] = ball
    local g = type(cfg.pin_grid) == "table" and cfg.pin_grid or {}
    for r = 1, num(g.rows, 0) do
        for c = 1, num(g.cols, 0) do
            local off = (g.stagger and r % 2 == 0) and num(g.dx, 50) / 2 or 0
            list[#list + 1] = { id = "pin:" .. r .. ":" .. c, static = true, shape = "circle", r = num(g.r, 5),
                x = num(g.x, 0) + (c - 1) * num(g.dx, 50) + off, y = num(g.y, 0) + (r - 1) * num(g.dy, 50),
                restitution = num(g.restitution, 0.3), friction = num(g.friction, 0.1), color = g.color or "steel" }
        end
    end
    for i, pin in ipairs(type(cfg.pins) == "table" and cfg.pins or {}) do
        local b = body_of(pin, "pin:" .. i, true)
        b.shape = b.shape or "circle"
        b.r = num(b.r, 5)
        b.color = b.color or "steel"
        list[#list + 1] = b
    end
    for i, o in ipairs(type(cfg.obstacles) == "table" and cfg.obstacles or {}) do
        list[#list + 1] = body_of(o, "block:" .. i, true)
    end
    local bg = type(cfg.brick_grid) == "table" and cfg.brick_grid or {}
    local colors = type(bg.colors) == "table" and bg.colors or {}
    for r = 1, num(bg.rows, 0) do
        for c = 1, num(bg.cols, 0) do
            local w, h, gap = num(bg.w, 60), num(bg.h, 20), num(bg.gap, 6)
            list[#list + 1] = { id = "brick:" .. r .. ":" .. c, static = true, brick = true,
                x = num(bg.x, 0) + (c - 1) * (w + gap) + w / 2, y = num(bg.y, 0) + (r - 1) * (h + gap) + h / 2, w = w, h = h,
                hits = num(bg.hits, 1), score = num(bg.score, 10), restitution = 1, friction = 0,
                color = colors[(r - 1) % math.max(1, #colors) + 1] or "red" }
        end
    end
    for i, b in ipairs(type(cfg.bricks) == "table" and cfg.bricks or {}) do
        local t = body_of(b, "brick:" .. i, true)
        t.brick, t.hits, t.score = true, num(t.hits, 1), num(t.score, 10)
        t.restitution, t.friction = num(t.restitution, 1), num(t.friction, 0)
        list[#list + 1] = t
    end
    if type(cfg.paddle) == "table" then
        local pd = cfg.paddle
        local bx, _, bw = rect(cfg.bounds, TABLES.pachinko.bounds)
        list[#list + 1] = { id = "paddle", static = true, x = num(pd.x, bx + bw / 2), y = num(pd.y, 600), w = num(pd.w, 100),
            h = num(pd.h, 14), restitution = 1, friction = 0, color = pd.color or "steel", picture = pd.picture }
    end
    for _, who in ipairs({ "mallet", "opponent" }) do
        local m = cfg[who]
        if type(m) == "table" then
            local hx, hy = xy(m.home, 640, who == "mallet" and 560 or 120)
            list[#list + 1] = { id = who == "mallet" and "mallet:you" or "mallet:them", shape = "circle", r = num(m.r, 26),
                x = hx, y = hy, density = num(m.density, 5), friction = 0.1, restitution = num(m.restitution, 0.5),
                fixed_rotation = true, color = m.color or "steel", picture = m.picture }
        end
    end
    local _, gap = wall_set(cfg)
    rails(cfg, gap, list)
    return list
end

-- The holes as parts (drawn as circles or boxes under the ball, never clicked), with what each one does.
local function hole_specs(cfg)
    local out = {}
    for i, h in ipairs(type(cfg.holes) == "table" and cfg.holes or {}) do
        local t = copy(h)
        t.id = t.id or ("hole:" .. i)
        t.score, t.against = num(t.score, 0), num(t.against, 0)
        t.sink_speed = num(t.sink_speed, num(cfg.sink_speed, 0))
        t.x, t.y = num(t.x, 0), num(t.y, 0)
        if t.r then t.w, t.h = 2 * t.r, 2 * t.r end
        t.w, t.h = num(t.w, 30), num(t.h, 30)
        out[#out + 1] = t
    end
    return out
end

local function hole_part(h)
    local part = { id = h.id, x = h.x - h.w / 2, y = h.y - h.h / 2, w = h.w, h = h.h, look_kind = "body",
        body = h.r and { shape = "circle", r = h.r } or { shape = "box", w = h.w, h = h.h },
        color = h.color or (h.win and "black" or "night"), layer = h.layer, looks = h.looks, picture = h.picture }
    if h.label ~= nil then part.label = h.label elseif h.score > 0 then part.label = tostring(h.score) end
    return part
end

-- ── a ball table at play ────────────────────────────────────────────────────
local function B_of(p) return p.kit and p.kit.ball end

local function pos(p, id) return num(K.get(p, id, "x"), 0), num(K.get(p, id, "y"), 0) end

local function hold(p, id, x, y, angle)
    K.set(p, id, "x", math.floor(x + 0.5))
    K.set(p, id, "y", math.floor(y + 0.5))
    if angle then K.set(p, id, "angle", math.floor(angle + 0.5)) end
    K.physics.velocity(p, id, 0, 0)
end

local function readouts(p, B)
    local cfg = B.cfg
    local v = { score = B.score, used = B.used, left = cfg.shots > 0 and math.max(0, cfg.shots - B.used) or "",
        lives = B.lives, against = B.against, round = B.round, rounds = cfg.rounds, target = B.target }
    for k, x in pairs({ value = B.score, score = B.score, used = B.used, left = v.left, lives = B.lives,
        against = B.against, round = B.round }) do K.set(p, "ball:score", k, x) end
    for _, name in ipairs(cfg.readouts) do
        local key = name == "balls" and "ball_balls" or ("ball_" .. name)
        K.set(p, "ball:" .. name, "label", word(key, v))
    end
end

local function target_of(cfg, round)
    if type(cfg.targets) == "table" and cfg.targets[round] then return num(cfg.targets[round], 0) end
    return num(cfg.target, 0)
end

-- A round begun: scores and balls as new, broken bricks back, the ball at its start.
local function begin_round(p, B)
    local cfg = B.cfg
    B.score, B.against, B.used, B.lives = 0, 0, 0, num(cfg.lives, 0)
    B.sunk_win, B.launch, B.fly, B.park = false, nil, 0, {}
    B.target = target_of(cfg, B.round)
    for id, b in pairs(B.bricks) do
        if B.gone[id] then
            B.gone[id] = nil
            K.set(p, id, "x", math.floor(b.x + 0.5))
            K.set(p, id, "y", math.floor(b.y + 0.5))
        end
        B.hits[id] = b.hits
    end
    B.spot = { B.start[1], B.start[2] }
    B.state = cfg.shot == "none" and "flying" or "ready"
    if cfg.shot == "none" then hold(p, "ball", B.start[1], B.start[2]) end
    B.hist = {}
    readouts(p, B)
end

local function new_state(p, cfg)
    local B = { cfg = cfg, round = 1, bricks = {}, gone = {}, hits = {}, park = {}, holes = hole_specs(cfg) }
    local sx, sy = xy(cfg.start, 0, 0)
    B.start = { sx, sy }
    for _, b in ipairs(ball_bodies(cfg)) do
        if b.brick then B.bricks[b.id] = { x = b.x, y = b.y, hits = b.hits, score = b.score } end
    end
    B.bx, B.by, B.bw, B.bh = rect(cfg.bounds, TABLES.pachinko.bounds)
    local d = type(cfg.drop_range) == "table" and cfg.drop_range or { B.bx + 20, B.bx + B.bw - 20 }
    B.drop_from, B.drop_to = num(d[1], B.bx + 20), num(d[2], B.bx + B.bw - 20)
    B.sweep_x, B.sweep_dir = B.drop_from, 1
    if cfg.shot == "drop" then B.start = { (B.drop_from + B.drop_to) / 2, num(cfg.drop_y, 90) } end
    if type(cfg.paddle) == "table" then B.paddle_x = num(cfg.paddle.x, B.bx + B.bw / 2) end
    p.kit.ball = B
    begin_round(p, B)
    return B
end

local function won_round(B)
    local g = B.cfg.goal
    if g == "hole" then return B.sunk_win end
    if g == "clear" then
        if next(B.bricks) == nil then return false end
        for id in pairs(B.bricks) do if not B.gone[id] then return false end end
        return true
    end
    if g == "points" then return B.score >= num(B.cfg.points, 1) end
    return B.score >= B.target
end

local function lost_round(B)
    local cfg = B.cfg
    if cfg.goal == "points" and B.against >= num(cfg.points, 1) then return true end
    if num(cfg.lives, 0) > 0 and B.lives <= 0 then return true end
    return B.state == "ready" and cfg.shots > 0 and B.used >= cfg.shots
end

-- After anything that scores or ends a shot: the round won (the next one begun, or the puzzle's goal met), or lost
-- (a wrong try, and the round begun again).
local function judge(p, B)
    if B.won then return end
    if won_round(B) then
        if B.round < B.cfg.rounds then
            B.round = B.round + 1
            begin_round(p, B)
        else
            B.won = true
            B.state = "done"
            readouts(p, B)
        end
    elseif lost_round(B) then
        begin_round(p, B)
        K.wrong(p, B.cfg.wrong_text)
    else
        readouts(p, B)
    end
end

-- The shot over: the ball back at its start (or where it stopped, with `returns = "stays"`), ready for the next.
local function shot_over(p, B, stays)
    local cfg = B.cfg
    if cfg.shot == "none" then
        hold(p, "ball", B.start[1], B.start[2])
        B.hist = {}
    else
        if stays then
            local x, y = pos(p, "ball")
            B.spot = { x, y }
        else
            B.spot = { B.start[1], B.start[2] }
        end
        B.state = "ready"
    end
    judge(p, B)
end

local function inside_hole(h, x, y)
    if h.r then return (x - h.x) ^ 2 + (y - h.y) ^ 2 <= h.r * h.r end
    return math.abs(x - h.x) <= h.w / 2 and math.abs(y - h.y) <= h.h / 2
end

-- The ball's speed (points a second) over the last tenth of a second or more.
local function speed(p, B, x, y)
    local h = B.hist
    h[#h + 1] = { t = p.clock, x = x, y = y }
    while #h > 2 and p.clock - h[2].t >= 150 do table.remove(h, 1) end
    local a = h[1]
    local dt = p.clock - a.t
    if dt <= 0 then return math.huge end
    return math.sqrt((x - a.x) ^ 2 + (y - a.y) ^ 2) * 1000 / dt
end

local function sink(p, B, h)
    B.score = B.score + h.score
    B.against = B.against + h.against
    if h.win then B.sunk_win = true end
    K.set(p, h.id, "count", num(K.get(p, h.id, "count"), 0) + 1)
    K.emit(p, "sunk", h.id, { ball = "ball", score = h.score, against = h.against })
    shot_over(p, B, false)
end

local function flying(p, B, ms)
    local cfg = B.cfg
    B.fly = B.fly + ms
    local x, y = pos(p, "ball")
    local v = speed(p, B, x, y)
    for _, h in ipairs(B.holes) do
        if inside_hole(h, x, y) and (h.sink_speed <= 0 or v <= h.sink_speed) then
            sink(p, B, h)
            return
        end
    end
    local m = num(cfg.out_margin, 40)
    if x < B.bx - m or x > B.bx + B.bw + m or y < B.by - m or y > B.by + B.bh + m then
        K.emit(p, "out", "ball", { x = x, y = y })
        if num(cfg.lives, 0) > 0 then B.lives = B.lives - 1 end
        if cfg.returns == "stays" then
            B.used = B.used + num(cfg.out_penalty, 0)
            B.spot = { B.last_spot[1], B.last_spot[2] }
            B.state = "ready"
            judge(p, B)
        else
            shot_over(p, B, false)
        end
        return
    end
    if cfg.shot == "aim" or cfg.shot == "drop" then
        if B.fly >= 250 and num(cfg.stop_speed, 0) > 0 and v < cfg.stop_speed then
            K.physics.velocity(p, "ball", 0, 0)
            B.rest = 0
            shot_over(p, B, cfg.returns == "stays")
            return
        end
        if B.fly >= 250 and K.get(p, "ball", "resting") == true then
            B.rest = (B.rest or 0) + ms
            if B.rest >= num(cfg.rest_ms, 400) then
                B.rest = 0
                shot_over(p, B, cfg.returns == "stays")
                return
            end
        else
            B.rest = 0
        end
        if num(cfg.shot_ms, 15000) > 0 and B.fly >= num(cfg.shot_ms, 15000) then shot_over(p, B, false) end
    end
end

-- Where the ball waits for its shot: at its spot, on the paddle, or in the dropper.
local function ready_place(p, B)
    local cfg = B.cfg
    if cfg.shot == "serve" and type(cfg.paddle) == "table" then
        local r = num(cfg.ball.r, 10)
        return B.paddle_x, num(cfg.paddle.y, 600) - num(cfg.paddle.h, 14) / 2 - r - 1
    elseif cfg.shot == "drop" then
        return B.drop_x or B.start[1], num(cfg.drop_y, 90)
    end
    return B.spot[1], B.spot[2]
end

local function dropper_x(p, B)
    if B.cfg.chooser == "sweep" then return B.sweep_x end
    local ptr = p.pointer or {}
    if ptr.inside then return clamp(ptr.x, B.drop_from, B.drop_to) end
    return B.drop_x or B.start[1]
end

-- A mallet sent toward a point at no more than its speed.
local function steer(p, id, tx, ty, top, ms)
    local x, y = pos(p, id)
    local dx, dy = tx - x, ty - y
    local d = math.sqrt(dx * dx + dy * dy)
    local v = math.min(top, d * 1000 / math.max(ms, 1))
    if d < 0.5 then K.physics.velocity(p, id, 0, 0) return end
    K.physics.velocity(p, id, dx / d * v, dy / d * v)
end

local function half(B, mine, r)
    local mid = B.by + B.bh / 2
    if mine then return mid + r, B.by + B.bh - r end
    return B.by + r, mid - r
end

local function opponent(p, B, ms)
    local o = B.cfg.opponent
    local r = num(o.r, 26)
    local br = num(B.cfg.ball.r, 16)
    local px, py = pos(p, "ball")
    local mx, my = pos(p, "mallet:them")
    local _, hy = xy(o.home, B.bx + B.bw / 2, B.by + 60)
    local y1, y2 = half(B, false, r)
    local tx, ty
    if py <= B.by + B.bh / 2 then
        local gx, gy = B.bx + B.bw / 2, B.by + B.bh
        local dx, dy = gx - px, gy - py
        local d = math.max(1, math.sqrt(dx * dx + dy * dy))
        dx, dy = dx / d, dy / d
        local bx, by = px - dx * (r + br + 6), py - dy * (r + br + 6)
        if my < py - 4 and math.sqrt((mx - bx) ^ 2 + (my - by) ^ 2) < r + br then
            tx, ty = px + dx * 40, py + dy * 40
        else
            tx, ty = bx, by
        end
    else
        tx, ty = clamp(px, B.bx + r, B.bx + B.bw - r), hy
    end
    steer(p, "mallet:them", clamp(tx, B.bx + r, B.bx + B.bw - r), clamp(ty, y1, y2), num(o.speed, 300), ms)
end

local function tick(p, ms)
    local B = B_of(p)
    if not B or B.won then return end
    local cfg = B.cfg
    local ptr = p.pointer or {}
    if type(cfg.paddle) == "table" then
        local w = num(cfg.paddle.w, 100)
        if cfg.paddle.control ~= "keys" and ptr.inside then B.paddle_x = ptr.x end
        B.paddle_x = clamp(B.paddle_x, B.bx + w / 2, B.bx + B.bw - w / 2)
        K.set(p, "paddle", "x", math.floor(B.paddle_x + 0.5))
    end
    if type(cfg.mallet) == "table" then
        local r = num(cfg.mallet.r, 26)
        local y1, y2 = half(B, true, r)
        local tx, ty = pos(p, "mallet:you")
        if ptr.inside then tx, ty = ptr.x, ptr.y end
        steer(p, "mallet:you", clamp(tx, B.bx + r, B.bx + B.bw - r), clamp(ty, y1, y2), num(cfg.mallet.speed, 1200), ms)
    end
    if type(cfg.opponent) == "table" then opponent(p, B, ms) end
    if cfg.chooser == "sweep" then
        B.sweep_x = B.sweep_x + B.sweep_dir * num(cfg.sweep_speed, 200) * ms / 1000
        if B.sweep_x >= B.drop_to then B.sweep_x, B.sweep_dir = B.drop_to, -1 end
        if B.sweep_x <= B.drop_from then B.sweep_x, B.sweep_dir = B.drop_from, 1 end
    end
    for _, id in ipairs(B.park) do
        if B.gone[id] then
            K.set(p, id, "x", PARK)
            K.set(p, id, "y", PARK)
        end
    end
    B.park = {}
    if cfg.shot == "drop" then
        if B.state == "ready" then B.drop_x = dropper_x(p, B) end
        K.set(p, "ball:pad", "drop_x", math.floor((B.drop_x or B.start[1]) + 0.5))
    end
    if B.launch then
        local l = B.launch
        B.launch = nil
        B.last_spot = { B.spot[1], B.spot[2] }
        B.used = B.used + 1
        B.state, B.fly, B.rest, B.hist = "flying", 0, 0, {}
        if l.at then hold(p, "ball", l.at[1], l.at[2]) else K.physics.velocity(p, "ball", l.vx, l.vy) end
        K.emit(p, "shot", "ball", { speed = l.speed, power = l.power })
        readouts(p, B)
        return
    end
    if B.state == "ready" then
        local x, y = ready_place(p, B)
        hold(p, "ball", x, y)
    elseif B.state == "flying" then
        flying(p, B, ms)
    end
end

-- A shot from the aim take: its power and the pointer as it was let go.
local function aimed(p, B, power, ax, ay)
    local cfg = B.cfg
    local bx, by = B.spot[1], B.spot[2]
    local dx, dy
    if cfg.aim == "fixed" then
        local a = math.rad(num(cfg.launch_angle, 0))
        dx, dy = math.cos(a), math.sin(a)
    else
        dx, dy = ax - bx, ay - by
        if cfg.aim == "away" then dx, dy = -dx, -dy end
    end
    local d = math.sqrt(dx * dx + dy * dy)
    if d < 1e-6 then dx, dy, d = 0, -1, 1 end
    dx, dy = dx / d, dy / d
    local share = power / 100
    if cfg.power_by == "distance" then
        share = clamp(math.sqrt((ax - bx) ^ 2 + (ay - by) ^ 2) / num(cfg.pull_max, 200), 0, 1)
    end
    local s = num(cfg.speed_min, 0) + share * (num(cfg.speed_max, 600) - num(cfg.speed_min, 0))
    if s < 1 then return end
    B.launch = { vx = dx * s, vy = dy * s, speed = math.floor(s + 0.5), power = power }
end

-- A click on the table: a token dropped, or the ball served off the paddle.
local function pad_click(p)
    local B = B_of(p)
    if not B or B.state ~= "ready" or B.launch or B.won then return end
    local cfg = B.cfg
    if cfg.shot == "drop" then
        local x = dropper_x(p, B)
        B.drop_x = x
        B.launch = { at = { x, num(cfg.drop_y, 90) }, speed = 0, power = 0 }
    elseif cfg.shot == "serve" then
        local a = math.rad(num(cfg.serve_angle, 25))
        local s = num(cfg.ball_speed, 450)
        B.launch = { vx = s * math.sin(a), vy = -s * math.cos(a), speed = s, power = 100 }
    end
end

local function on_contact(p, event, part, data)
    local B = B_of(p)
    if not B or B.state ~= "flying" or B.won then return end
    local cfg = B.cfg
    local b = B.bricks[part]
    if b and data and data.with == "ball" and not B.gone[part] then
        B.hits[part] = (B.hits[part] or b.hits) - 1
        K.set(p, part, "hits", B.hits[part])
        if B.hits[part] <= 0 then
            B.gone[part] = true
            B.score = B.score + b.score
            B.park[#B.park + 1] = part
            K.emit(p, "broke", part, { score = b.score })
            judge(p, B)
        end
    elseif part == "ball" and data and data.with == "paddle" and cfg.shot == "serve" then
        local px = pos(p, "paddle")
        local bx = pos(p, "ball")
        local off = clamp((bx - px) / (num(cfg.paddle.w, 100) / 2), -1, 1)
        local a = math.rad(off * num(cfg.max_angle, 60))
        local s = num(cfg.ball_speed, 450)
        K.physics.velocity(p, "ball", s * math.sin(a), -s * math.cos(a))
    end
end

local function enter(p)
    local cfg = p.def.ball_table
    if type(cfg) ~= "table" then return end
    new_state(p, cfg)
    K.on(p, "aim", function(pp, _, part, data)
        local B = B_of(pp)
        if part == "ball:pad" and B and B.state == "ready" and not B.launch and not B.won and B.cfg.shot == "aim" then
            aimed(pp, B, num(data and data.power, 0), num(data and data.x, 0), num(data and data.y, 0))
        end
    end)
    K.on(p, "contact", on_contact)
    K.on(p, "press", function(pp, _, part)
        if part == "ball:pad" then pad_click(pp) end
    end)
    K.on(p, "key", function(pp, _, part, data)
        local B = B_of(pp)
        if part ~= "ball:pad" or not B or type(B.cfg.paddle) ~= "table" or not data then return end
        local step = num(B.cfg.paddle.key_step, 30)
        if data.does == "left" then B.paddle_x = B.paddle_x - step elseif data.does == "right" then B.paddle_x = B.paddle_x + step end
    end)
end

local function reset(p)
    local B = B_of(p)
    if B then new_state(p, B.cfg) end
end

-- The aim while the table is held (a line from the ball, as long as the shot is strong), and the dropper.
local function draw_extra(p)
    local B = B_of(p)
    if not B or B.won or B.state ~= "ready" then return end
    local cfg = B.cfg
    if cfg.shot == "aim" then
        local d = K.take_down(p)
        if not (d and d.id == "ball:pad") then return end
        local bx, by = B.spot[1], B.spot[2]
        local ax, ay = num(K.get(p, "ball:pad", "aim_x"), bx), num(K.get(p, "ball:pad", "aim_y"), by)
        local dx, dy
        if cfg.aim == "fixed" then
            local a = math.rad(num(cfg.launch_angle, 0))
            dx, dy = math.cos(a), math.sin(a)
        else
            dx, dy = ax - bx, ay - by
            if cfg.aim == "away" then dx, dy = -dx, -dy end
        end
        local n = math.sqrt(dx * dx + dy * dy)
        if n < 1e-6 then return end
        local share = num(K.get(p, "ball:pad", "power"), 0) / 100
        if cfg.power_by == "distance" then share = clamp(n / num(cfg.pull_max, 200), 0, 1) end
        local len = 30 + 120 * share
        neo.draw.line(bx, by, bx + dx / n * len, by + dy / n * len, cfg.aim_color or R.theme.mark, 3)
    elseif cfg.shot == "drop" then
        local x, y = B.drop_x or B.start[1], num(cfg.drop_y, 90) - num(cfg.ball.r, 12) - 6
        neo.draw.poly({ x - 10, y - 12, x + 10, y - 12, x, y }, cfg.aim_color or R.theme.mark, true)
    end
end

-- ── the options ─────────────────────────────────────────────────────────────
local function ball_schema(with_table)
    local s = {}
    if with_table then
        s[1] = { id = "table", type = "choice", default = "pachinko", group = "table", label = "Table",
            choices = { "pachinko", "mini_golf", "skee_ball", "bricks", "air_hockey" }, help = "pachinko: pins and holes; mini_golf: a ball putted into a hole; skee_ball: a ball rolled into scoring rings; bricks: a paddle and bricks; air_hockey: mallets and a puck against an opponent." }
    end
    for _, o in ipairs({
        { id = "bounds", type = "list", group = "table", label = "Table (x, y, w, h)", help = "The table's box (x, y, w, h)." },
        { id = "walls", type = "list", group = "table", label = "Walls (left, right, top, bottom)", help = "Which sides have walls: left, right, top, bottom." },
        { id = "goal_gap", type = "number", min = 0, group = "table", label = "Gap in the top and bottom walls (points)", help = "The width of the gap in the top and bottom walls (air hockey's goals)." },
        { id = "wall_restitution", type = "number", min = 0, group = "table", label = "Walls' bounce", help = "How much the walls bounce the ball back (0: none, 1: all of its speed)." },
        { id = "show_walls", type = "bool", default = false, group = "table", label = "Walls drawn", help = "The walls are drawn." },
        { id = "gravity", type = "list", group = "table", label = "Gravity (points a second, each second)", help = "How fast the ball falls faster (points a second, each second; 0: none)." },
        { id = "ball", type = "list", group = "ball", label = "The ball (r, color, picture, density, friction, restitution, linear_damping)", help = "The ball: { r, color, picture, density, friction, restitution, linear_damping }." },
        { id = "start", type = "list", group = "ball", label = "Where the ball starts (x, y)", help = "Where the ball starts (x, y)." },
        { id = "pins", type = "list", group = "board", label = "Pins (each x, y, r)", help = "Pins, each { x, y, r }." },
        { id = "pin_grid", type = "list", group = "board", label = "Pins in rows (rows, cols, x, y, dx, dy, r, stagger)", help = "Pins in rows: { rows, cols, x, y, dx, dy, r, stagger }." },
        { id = "obstacles", type = "list", group = "board", label = "Walls, bumpers and funnels (bodies; fixed unless static = false)", help = "Walls, bumpers and funnels as bodies (fixed unless static = false)." },
        { id = "holes", type = "list", group = "holes", label = "Holes (x, y, r or w and h, score, against, win, sink_speed, id, label, color)", help = "Holes: { x, y, r or w and h, score, against, win, sink_speed, id, label, color }." },
        { id = "sink_speed", type = "number", min = 0, group = "holes", label = "A hole takes the ball below (points a second; 0: at any speed)", help = "A hole takes the ball only below this speed (points a second; 0: at any speed)." },
        { id = "bricks", type = "list", group = "bricks", label = "Bricks (bodies: x, y, w, h, hits, score)", help = "Bricks as bodies: { x, y, w, h, hits, score }." },
        { id = "brick_grid", type = "list", group = "bricks", label = "Bricks in rows (rows, cols, x, y, w, h, gap, hits, score, colors)", help = "Bricks in rows: { rows, cols, x, y, w, h, gap, hits, score, colors }." },
        { id = "paddle", type = "list", group = "paddle", label = "Paddle (w, h, y, control: pointer or keys, key_step, color)", help = "The paddle: { w, h, y, control = pointer or keys, key_step, color }." },
        { id = "mallet", type = "list", group = "paddle", label = "The player's mallet (r, speed, home, color)", help = "The player's mallet: { r, speed, home, color }." },
        { id = "opponent", type = "list", by_level = true, group = "opponent", label = "The opponent's mallet (r, speed, home, color)", help = "The opponent's mallet: { r, speed, home, color }; speed 0 stands still." },
        { id = "shot", type = "choice", choices = { "aim", "drop", "serve", "none" }, group = "shot", label = "A shot", help = "aim: aimed and shot; drop: dropped from above; serve: served from the paddle; none: no shot." },
        { id = "aim", type = "choice", choices = { "toward", "away", "fixed" }, group = "shot", label = "Aimed (toward the pointer, pulled back, or fixed)", help = "toward: toward the pointer; away: pulled back from it; fixed: at the fixed aim." },
        { id = "launch_angle", type = "number", group = "shot", label = "Fixed aim (degrees clockwise from the right)", help = "The fixed aim, in degrees clockwise from the right." },
        { id = "power_by", type = "choice", choices = { "charge", "distance" }, group = "shot", label = "Power by", help = "charge: held to charge; distance: by how far it is pulled." },
        { id = "charge_ms", type = "int", min = 1, by_level = true, group = "shot", label = "Time to full power (ms)", help = "How long the power takes to reach full while held." },
        { id = "curve", type = "choice", choices = { "linear", "ease_in", "ease_out", "pingpong" }, group = "shot", label = "Power curve", help = "How the power rises: linear, ease_in, ease_out, or pingpong (up and down again while held)." },
        { id = "wobble", type = "number", min = 0, by_level = true, group = "shot", label = "Wobble (points)", help = "How far the aim wobbles (points)." },
        { id = "pull_max", type = "number", min = 1, group = "shot", label = "Pull for full power (points)", help = "How far a pull gives full power (points)." },
        { id = "speed_min", type = "number", min = 0, group = "shot", label = "Slowest shot (points a second)", help = "The slowest a shot goes (points a second)." },
        { id = "speed_max", type = "number", min = 0, by_level = true, group = "shot", label = "Fastest shot (points a second)", help = "The fastest a shot goes (points a second)." },
        { id = "ball_speed", type = "number", min = 1, by_level = true, group = "shot", label = "Served ball's speed (points a second)", help = "The speed a served ball goes at (points a second)." },
        { id = "serve_angle", type = "number", group = "shot", label = "Serve (degrees from straight up)", help = "The way a ball is served, in degrees from straight up." },
        { id = "max_angle", type = "number", min = 0, max = 89, group = "shot", label = "Paddle's widest turn (degrees)", help = "How far the paddle turns the ball at its ends (degrees)." },
        { id = "drop_y", type = "number", group = "shot", label = "Drop height (y)", help = "The height a ball is dropped from (y)." },
        { id = "drop_range", type = "list", group = "shot", label = "Drop between (x1, x2)", help = "Where along the top a ball may be dropped (x1, x2)." },
        { id = "chooser", type = "choice", choices = { "pointer", "sweep" }, group = "shot", label = "Drop place", help = "pointer: dropped where the pointer is; sweep: the dropper sweeps across and a click drops it." },
        { id = "sweep_speed", type = "number", min = 0, by_level = true, group = "shot", label = "Dropper's sweep (points a second)", help = "How fast the dropper sweeps (points a second)." },
        { id = "keys", type = "list", group = "shot", label = "Keys (left, right, press)", help = "The keys that move left, move right and shoot." },
        { id = "aim_color", type = "text", group = "shot", label = "The aim line's color", help = "The color of the aim line (else the theme's mark color)." },
        { id = "goal", type = "choice", choices = { "score", "hole", "clear", "points" }, group = "rules", label = "A round is won by", help = "What wins a round: score (a score reached), hole (the ball sunk), clear (every brick gone), points (goals scored)." },
        { id = "shots", type = "int", min = 0, by_level = true, group = "rules", label = "Balls a round (0: no end)", help = "How many balls a round (0: no end)." },
        { id = "target", type = "int", min = 0, by_level = true, group = "rules", label = "Score to reach", help = "The score to reach." },
        { id = "targets", type = "list", by_level = true, group = "rules", label = "Score to reach, by round", help = "The score to reach in each round." },
        { id = "rounds", type = "int", default = 1, min = 1, by_level = true, group = "rules", label = "Rounds", help = "How many rounds." },
        { id = "lives", type = "int", min = 0, by_level = true, group = "rules", label = "Lives (balls lost off the table)", help = "How many balls may be lost off the table." },
        { id = "points", type = "int", min = 1, by_level = true, group = "rules", label = "Goals to win a match", help = "How many goals win the match." },
        { id = "returns", type = "choice", choices = { "start", "stays" }, group = "rules", label = "After a shot the ball", help = "After a shot the ball goes back to the start, or stays where it stopped." },
        { id = "out_penalty", type = "int", min = 0, group = "rules", label = "Strokes added for a ball off the table", help = "Strokes added for a ball off the table." },
        { id = "out_margin", type = "number", default = 40, min = 0, group = "rules", label = "Off the table past (points)", help = "A ball this far past the table's edge is off it (points)." },
        { id = "stop_speed", type = "number", min = 0, group = "rules", label = "A rolling ball stops below (points a second; 0: never)", help = "A rolling ball below this speed stops (points a second; 0: never)." },
        { id = "rest_ms", type = "int", default = 400, min = 0, group = "rules", label = "A shot ends at rest for (ms)", help = "A shot ends once the ball has rested so long." },
        { id = "shot_ms", type = "int", default = 15000, min = 0, group = "rules", label = "A shot ends after (ms; 0: never)", help = "A shot ends after so long (0: never)." },
        { id = "tries", type = "int", min = 1, by_level = true, group = "lose", label = "Rounds lost before the puzzle is lost", help = "So many rounds lost lose the puzzle." },
        { id = "time_ms", type = "int", min = 0, by_level = true, group = "lose", label = "Lost after (ms)", help = "The puzzle is lost after so long." },
        { id = "lose_outcome", type = "answer", default = "reset", group = "lose", label = "As it is lost (an outcome)",
            help = "The outcome as the puzzle is lost: a name (reset, leave, lose...) or a table (say, flag, flags, sound, reset...)." },
        { id = "wrong_text", type = "text", group = "lose", label = "Said as a round is lost", help = "What is said as a round is lost." },
        { id = "readouts", type = "list", group = "readouts", label = "Shown (score, balls, strokes, lives, points, round)", help = "What is shown: score, balls, strokes, lives, points, round." },
        { id = "readout_at", type = "list", group = "readouts", label = "Readouts' place (x, y)", help = "Where the readouts stand (x, y)." },
    }) do s[#s + 1] = o end
    return s
end

local function lose_of(cfg)
    if not cfg.tries and not cfg.time_ms then return nil end
    return { tries = cfg.tries, time_ms = cfg.time_ms, outcome = cfg.lose_outcome }
end

local function expand_table(opts, base)
    local cfg = table_options(opts, base)
    cfg.shots = num(cfg.shots, 0)
    cfg.rounds = num(cfg.rounds, 1)
    cfg.readouts = type(cfg.readouts) == "table" and cfg.readouts or {}
    cfg.ball = type(cfg.ball) == "table" and cfg.ball or {}
    local walls = wall_set(cfg)
    local phys = { kind = "physics", gravity = cfg.gravity, walls = walls, bounds = cfg.bounds,
        wall_restitution = cfg.wall_restitution, wall_friction = 0.1, show_walls = cfg.show_walls, bodies = ball_bodies(cfg) }
    local parts = {}
    for _, h in ipairs(hole_specs(cfg)) do parts[#parts + 1] = hole_part(h) end
    local bx, by, bw, bh = rect(cfg.bounds, TABLES.pachinko.bounds)
    local pad = { id = "ball:pad", x = bx, y = by, w = bw, h = bh, inert = true, takes = {} }
    if cfg.shot == "drop" or cfg.shot == "serve" then pad.takes[1] = "press" end
    if cfg.shot == "aim" then
        pad.takes[#pad.takes + 1] = { take = "aim", charge_ms = num(cfg.charge_ms, 1000), curve = cfg.curve or "linear",
            wobble = num(cfg.wobble, 0) }
    end
    local keys = cfg.keys
    if keys == nil and type(cfg.paddle) == "table" and cfg.paddle.control == "keys" then
        keys = { left = "left", right = "right", space = "press" }
    elseif keys == nil and cfg.shot == "drop" then
        keys = { space = "press" }
    end
    if type(keys) == "table" then pad.takes[#pad.takes + 1] = { take = "key", keys = keys } end
    parts[#parts + 1] = pad
    local rx, ry = xy(cfg.readout_at, bx + bw + 20, by)
    for i, name in ipairs(cfg.readouts) do
        parts[#parts + 1] = { id = "ball:" .. name, x = rx, y = ry + (i - 1) * 40, w = 220, h = 32, color = R.theme.veil,
            text_color = R.theme.veil_text, size = R.theme.text_body, label = "" }
    end
    return { ball_table = cfg, structures = { phys }, parts = parts, goals = { { kind = "ball_table" } }, lose = lose_of(cfg) }
end

K.register("goal", "ball_table", {
    schema = {},
    check = function(p)
        local B = B_of(p)
        if not B then return false, 0 end
        if B.won then return true, 1 end
        local cfg = B.cfg
        local share = 0
        if cfg.goal == "score" and B.target > 0 then share = B.score / B.target
        elseif cfg.goal == "points" then share = B.score / num(cfg.points, 1) end
        return false, clamp((B.round - 1 + clamp(share, 0, 1)) / cfg.rounds, 0, 1)
    end,
})

-- Bricks broken are no longer drawn.
K.base_hook("ball", {
    dress = function(p, m, out)
        local B = B_of(p)
        if not B then return end
        for _, raw in ipairs(out) do
            if raw.id and B.gone[raw.id] then raw.hidden = true end
        end
    end,
})

K.preset("ball", {
    about = "Ball tables: pins and holes, mini golf, skee-ball, a paddle and bricks, air hockey against an opponent; table art, walls, shots and scores.",
    player = "Aims and shoots (or moves the paddle) to score.",
    examples = { "a pin board of falling balls", "a round of mini golf", "a rolled ball into scoring rings", "bricks broken with a paddle" },
    start = { title = "Pachinko", shots = 3, target = 60 },
    schema = ball_schema(true),
    expand = function(opts) return expand_table(opts, opts.table) end,
    enter = enter, tick = tick, reset = reset, draw_extra = draw_extra,
})

K.preset("drop_machine", {
    about = "Tokens dropped through pins and funnels into cases; rounds, tries and a score.",
    player = "Picks where to drop each token to land it in the best case.",
    examples = { "a coin pusher", "a token machine at a fair", "a pin board of prizes" },
    start = { title = "Token drop", target = 30, shots = 3 },
    schema = ball_schema(false),
    expand = function(opts) return expand_table(opts, "drop_machine") end,
    enter = enter, tick = tick, reset = reset, draw_extra = draw_extra,
})

-- ── physics_stack ───────────────────────────────────────────────────────────
-- Pieces wait at their places (held there) until they are dragged (`mode = "drag"`), or are given one at a time
-- (`mode = "drop"`): the piece given hangs at `drop_y` under the pointer, turns with the Turn button or a key, and
-- falls when the table is clicked. Solved when every piece has rested inside `fit` for `for_ms` together.
local function S_of(p) return p.kit and p.kit.stack end

local STACK_PIECES = {
    { w = 200, h = 60, color = "red" }, { w = 100, h = 100, color = "green" }, { w = 100, h = 100, color = "blue" },
}

local function stack_state(p, cfg)
    local S = { cfg = cfg, held = {}, queue = {}, given = nil, wait = 0 }
    for _, pc in ipairs(cfg.pieces) do
        S.held[pc.id] = { x = pc.x, y = pc.y, angle = num(pc.angle, 0) }
        S.queue[#S.queue + 1] = pc.id
    end
    p.kit.stack = S
    return S
end

local function stack_turn(p, id)
    local S = S_of(p)
    if not S or not id or num(S.cfg.turn_step, 0) == 0 then return end
    local h = S.held[id]
    local from = h and h.angle or num(K.get(p, id, "angle"), 0)
    local to = from + S.cfg.turn_step
    if h then h.angle = to else K.set(p, id, "angle", math.floor(to + 0.5)) end
    K.emit(p, "turn", id, { from = from, to = to })
end

local function stack_drop(p)
    local S = S_of(p)
    if not S or S.cfg.mode ~= "drop" or not S.given then return end
    local id = S.given
    S.held[id] = nil
    S.given, S.wait = nil, num(S.cfg.next_ms, 700)
    K.emit(p, "drop", id, { piece = id })
end

local function stack_tick(p, ms)
    local S = S_of(p)
    if not S then return end
    local cfg = S.cfg
    local bx, by, bw, bh = rect(cfg.bounds, { 340, 100, 600, 500 })
    if cfg.mode == "drop" then
        if S.given == nil then
            S.wait = S.wait - ms
            if S.wait <= 0 then
                for _, id in ipairs(S.queue) do
                    if S.held[id] then S.given = id break end
                end
            end
        end
        if S.given then
            local h = S.held[S.given]
            local ptr = p.pointer or {}
            if ptr.inside then h.x = clamp(ptr.x, bx, bx + bw) end
            h.y = num(cfg.drop_y, by + 60)
        end
    end
    for id, h in pairs(S.held) do hold(p, id, h.x, h.y, h.angle) end
    local m = num(cfg.out_margin, 80)
    for _, pc in ipairs(cfg.pieces) do
        if not S.held[pc.id] then
            local x, y = pos(p, pc.id)
            if x < bx - m or x > bx + bw + m or y < by - m or y > by + bh + m then
                S.held[pc.id] = { x = pc.x, y = pc.y, angle = num(pc.angle, 0) }
                hold(p, pc.id, pc.x, pc.y, pc.angle)
                if cfg.fall == "wrong" then K.wrong(p, cfg.wrong_text) end
            end
        end
    end
end

local function stack_enter(p)
    local cfg = p.def.stack_table
    if type(cfg) ~= "table" then return end
    stack_state(p, cfg)
    K.on(p, "pick", function(pp, _, part)
        local S = S_of(pp)
        if S and S.held[part] and S.cfg.mode == "drag" then
            S.held[part] = nil
            S.last = part
        elseif S and S.cfg.mode == "drag" then
            S.last = part
        end
    end)
    K.on(p, "rotate", function(pp, _, part, data)
        local S = S_of(pp)
        if S and S.held[part] and data then S.held[part].angle = data.to end
    end)
    K.on(p, "press", function(pp, _, part)
        local S = S_of(pp)
        if not S then return end
        if part == "stack:pad" and S.cfg.mode == "drop" then stack_drop(pp)
        elseif part == "stack:turn" then stack_turn(pp, S.given or S.last) end
    end)
    K.on(p, "key", function(pp, _, part, data)
        if part == "stack:pad" and data and data.does == "turn" then
            local S = S_of(pp)
            if S then stack_turn(pp, S.given or S.last) end
        end
    end)
end

K.preset("physics_stack", {
    about = "Objects dropped and turned under physics until all fit and stay still.",
    player = "Drops and turns the objects so the stack stands.",
    examples = { "blocks stacked into a tower", "crates fitted in a cart", "stones balanced on a beam" },
    start = { title = "Fit the boxes", show_walls = true },
    schema = {
        { id = "bounds", type = "list", default = { 340, 100, 600, 500 }, group = "table", label = "Table (x, y, w, h)", help = "The table's box (x, y, w, h)." },
        { id = "walls", type = "list", default = { "left", "right", "bottom" }, group = "table", label = "Walls (left, right, top, bottom)", help = "Which sides have walls: left, right, top, bottom." },
        { id = "gravity", type = "list", default = { 0, 600 }, group = "table", label = "Gravity (points a second, each second)", help = "How fast things fall faster (points a second, each second)." },
        { id = "show_walls", type = "bool", default = false, group = "table", label = "Walls drawn", help = "The walls are drawn." },
        { id = "fit", type = "list", default = { 490, 400, 300, 200 }, group = "fit", label = "Box every piece must rest in (x, y, w, h)", help = "The box every piece must rest inside (x, y, w, h)." },
        { id = "box_walls", type = "bool", default = true, group = "fit", label = "The box has sides and a floor", help = "The fit box has sides and a floor." },
        { id = "fit_color", type = "text", group = "fit", label = "The fit box's color", help = "The color the fit box is drawn in (else the theme's mark color)." },
        { id = "pieces", type = "list", default = STACK_PIECES, group = "pieces", label = "Pieces (bodies: shape, w, h, r, points, x, y, angle, color, picture)", help = "The pieces as bodies: { shape, w, h, r, points, x, y, angle, color, picture }." },
        { id = "piece", type = "list", default = {}, group = "pieces", label = "Every piece's (density, friction, restitution)", help = "What every piece is made of: { density, friction, restitution }." },
        { id = "mode", type = "choice", default = "drag", choices = { "drag", "drop" }, group = "play", label = "Pieces are", help = "drag: the pieces are dragged into place; drop: given one at a time, turned, then dropped." },
        { id = "turn_step", type = "int", default = 90, min = 0, max = 360, group = "play", label = "A turn (degrees; 0: none)", help = "How far Turn turns a piece (degrees; 0: no turning)." },
        { id = "drop_y", type = "number", group = "play", label = "Height a piece is given at (y)", help = "The height a piece is given at (y)." },
        { id = "next_ms", type = "int", default = 700, min = 0, group = "play", label = "Next piece after (ms)", help = "The next piece is given after so long." },
        { id = "keys", type = "list", default = { up = "turn", space = "press" }, group = "play", label = "Keys (turn, press)", help = "The keys that turn and drop a piece." },
        { id = "for_ms", type = "int", default = 2000, min = 0, by_level = true, group = "rules", label = "Still for (ms)", help = "Every piece must rest in the box together for so long." },
        { id = "check", type = "choice", default = "auto", choices = { "auto", "try" }, group = "rules", label = "Judged", help = "try: judged when Try (or the handle) is pressed; auto: solved as soon as it is right." },
        { id = "fall", type = "choice", default = "wrong", choices = { "return", "wrong" }, group = "rules", label = "A piece off the table", help = "A piece off the table: return (it goes back) or wrong (a wrong try)." },
        { id = "out_margin", type = "number", default = 80, min = 0, group = "rules", label = "Off the table past (points)", help = "A piece this far past the table's edge is off it (points)." },
        { id = "tries", type = "int", min = 1, by_level = true, group = "lose", label = "Wrong tries before the puzzle is lost", help = "So many wrong tries lose the puzzle." },
        { id = "time_ms", type = "int", min = 0, by_level = true, group = "lose", label = "Lost after (ms)", help = "The puzzle is lost after so long." },
        { id = "lose_outcome", type = "answer", default = "reset", group = "lose", label = "As it is lost (an outcome)",
            help = "The outcome as the puzzle is lost: a name (reset, leave, lose...) or a table (say, flag, flags, sound, reset...)." },
        { id = "wrong_text", type = "text", group = "lose", label = "Said as a piece falls off", help = "What is said as a piece falls off." },
    },
    expand = function(opts)
        local cfg = copy(opts)
        local bx, by, bw, bh = rect(cfg.bounds, { 340, 100, 600, 500 })
        local fx, fy, fw, fh = rect(cfg.fit, { 490, 400, 300, 200 })
        local bodies, pieces, ids = {}, {}, {}
        for i, pc in ipairs(type(cfg.pieces) == "table" and cfg.pieces or {}) do
            local b = {}
            for k, v in pairs(type(cfg.piece) == "table" and cfg.piece or {}) do b[k] = copy(v) end
            for k, v in pairs(pc) do b[k] = copy(v) end
            b.id = b.id or ("piece:" .. i)
            local ph = b.h or (2 * num(b.r, 30))
            b.x = num(b.x, bx + 80)
            b.y = num(b.y, by + 60 + (i - 1) * 110 + ph / 2 - 50)
            b.static = false
            b.drag = cfg.mode == "drag"
            if cfg.mode == "drag" and num(cfg.turn_step, 0) > 0 and b.takes == nil then
                b.takes = { { take = "rotate", by = "right_click", steps = math.max(1, math.floor(360 / cfg.turn_step + 0.5)), spin = false } }
            end
            bodies[#bodies + 1] = b
            pieces[#pieces + 1] = { id = b.id, x = b.x, y = b.y, angle = num(b.angle, 0) }
            ids[#ids + 1] = b.id
        end
        if cfg.box_walls then
            bodies[#bodies + 1] = { id = "box:left", static = true, x = fx - 6, y = fy + fh / 2, w = 12, h = fh, color = "stone" }
            bodies[#bodies + 1] = { id = "box:right", static = true, x = fx + fw + 6, y = fy + fh / 2, w = 12, h = fh, color = "stone" }
            bodies[#bodies + 1] = { id = "box:floor", static = true, x = fx + fw / 2, y = fy + fh + 6, w = fw + 24, h = 12, color = "stone" }
        end
        local fit_color = cfg.fit_color
        local parts = {
            { id = "stack:fit", x = fx, y = fy, w = fw, h = fh, color = fit_color, look_kind = "outline" },
        }
        local pad = { id = "stack:pad", x = bx, y = by, w = bw, h = bh, inert = true,
            takes = { { take = "key", keys = cfg.keys } } }
        if cfg.mode == "drop" then table.insert(pad.takes, 1, "press") end
        table.insert(parts, 1, pad)
        if num(cfg.turn_step, 0) > 0 then
            parts[#parts + 1] = { id = "stack:turn", x = bx + bw + 20, y = by, w = 120, h = 36, label = word("stack_turn", {}),
                look_kind = "button_face", takes = { "press" } }
        end
        cfg.pieces = pieces
        cfg.drop_y = cfg.drop_y or (by + 60)
        local lose
        if cfg.tries or cfg.time_ms then lose = { tries = cfg.tries, time_ms = cfg.time_ms, outcome = cfg.lose_outcome } end
        return {
            stack_table = cfg,
            structures = { { kind = "physics", gravity = cfg.gravity, walls = cfg.walls, bounds = cfg.bounds, show_walls = cfg.show_walls,
                bodies = bodies } },
            parts = parts,
            goals = { { kind = "still", parts = ids, for_ms = cfg.for_ms, inside = { fx, fy, fw, fh } } },
            check = cfg.check == "try" and "try" or nil,
            lose = lose,
        }
    end,
    enter = stack_enter,
    tick = stack_tick,
    reset = function(p)
        local S = S_of(p)
        if S then stack_state(p, S.cfg) end
    end,
})

-- ── for the solver's search: shots tried, by the table's own way of shooting ──
-- While the ball waits for its shot: held charges of the pad (a tenth of the charge time to all of it), drags pulled
-- back from the ball in eight ways at four lengths (aimed away by distance), or tokens dropped at five places along
-- the dropper; each then a wait for the ball to come to rest; else a wait. States are told apart by the score, the
-- shots used, the lives, the round and where the ball lies; nearer the goal the higher the score (or, for a hole,
-- the nearer the ball to a winning hole).
local function ball_moves(p, targets)
    local B = B_of(p)
    if not B then return nil end
    local cfg = B.cfg
    if B.state ~= "ready" or B.launch then return { { "wait 500" } } end
    local ax, ay = R.area.x, R.area.y
    local out = {}
    local settle = cfg.goal == "hole" and "wait 3000" or "wait 4000"
    if cfg.shot == "aim" and cfg.power_by == "distance" then
        local bx, by = B.spot[1], B.spot[2]
        local reach = num(cfg.pull_max, 200)
        for k = 0, 7 do
            local a = k * math.pi / 4
            for _, f in ipairs({ 0.25, 0.5, 0.75, 1 }) do
                local tx, ty = bx + math.cos(a) * reach * f, by + math.sin(a) * reach * f
                out[#out + 1] = { string.format("down %d %d", math.floor(ax + bx), math.floor(ay + by)),
                    string.format("move %d %d", math.floor(ax + tx), math.floor(ay + ty)), "up", settle }
            end
        end
    elseif cfg.shot == "aim" then
        local full = num(cfg.charge_ms, 1000)
        for _, f in ipairs({ 0.1, 0.25, 0.4, 0.55, 0.7, 0.85, 1 }) do
            out[#out + 1] = { "hold puzzle:ball:pad " .. math.floor(full * f), settle }
        end
    elseif cfg.shot == "drop" then
        for k = 0, 4 do
            local x = B.drop_from + (B.drop_to - B.drop_from) * k / 4
            out[#out + 1] = { string.format("click %d %d", math.floor(ax + x), math.floor(ay + num(cfg.drop_y, 90) + 10)), settle }
        end
    else
        return nil
    end
    out[#out + 1] = { "wait 500" }
    return out
end

local function ball_state(p)
    local B = B_of(p)
    if not B then return nil end
    local x, y = pos(p, "ball")
    return table.concat({ B.score or 0, B.used or 0, B.lives or 0, B.round or 0, tostring(B.state),
        math.floor(x / 20), math.floor(y / 20) }, ";")
end

local function ball_near(p)
    local B = B_of(p)
    if not B then return nil end
    local cfg = B.cfg
    if cfg.goal == "hole" then
        local x, y = pos(p, "ball")
        local best
        for _, h in ipairs(type(cfg.holes) == "table" and cfg.holes or {}) do
            if h.win then
                local d = math.sqrt((num(h.x, 0) - x) ^ 2 + (num(h.y, 0) - y) ^ 2)
                if not best or d < best then best = d end
            end
        end
        return best and 1 / (1 + best / 50) or nil
    end
    if (B.target or 0) > 0 then return math.min(1, (B.score or 0) / B.target) end
    return nil
end

for _, name in ipairs({ "ball", "drop_machine" }) do
    local spec = K.presets[name]
    if spec then spec.solve_moves, spec.solve_state, spec.solve_near = ball_moves, ball_state, ball_near end
end
-- ── for the solver: tables played (R.solver.play_out), and stacks dropped ───
-- A paddle table (bricks): served, then the paddle kept where the ball will come down (its path drawn on, off the
-- side walls), set off from the ball by a share of its half width so that the ball goes back toward the nearest
-- brick left; by the pointer or by the paddle's keys, as its control says. A mallet table (air hockey): with the puck
-- in the player's half, the mallet goes back behind it on the line from the opponent's goal and then runs through
-- it; with the puck away, it waits in front of its own goal across from the puck.
local function ball_answer(p)
    local B = B_of(p)
    if not (B and R.solver and R.solver.play_out) then return nil end
    local cfg = B.cfg
    local paddle, mallet = type(cfg.paddle) == "table", type(cfg.mallet) == "table"
    if not (paddle and cfg.shot == "serve") and not mallet then return nil end
    local ax, ay = R.area.x, R.area.y
    local last
    local function decide(pp)
        local b = B_of(pp)
        if not b or b.won then return nil end
        local c = b.cfg
        local x, y = pos(pp, "ball")
        local vx, vy = 0, 0
        if last and pp.clock and last.clock and pp.clock > last.clock then
            local dt = (pp.clock - last.clock) / 1000
            vx, vy = (x - last.x) / dt, (y - last.y) / dt
        end
        last = { x = x, y = y, clock = pp.clock }
        if paddle then
            local keys = c.paddle.control == "keys"
            local w = num(c.paddle.w, 100)
            local py = num(c.paddle.y, 600)
            if b.state == "ready" and not b.launch then
                last = nil
                if keys then return { "key 32", "wait 100" } end
                return { "click puzzle:ball:pad", "wait 100" }
            end
            -- (Where the ball comes down to the paddle, its path folded off the side walls.)
            local tx = x
            if vy > 1 then
                tx = x + vx * (py - y) / vy
                local lo, hi = b.bx + num(c.ball.r, 10), b.bx + b.bw - num(c.ball.r, 10)
                local span = hi - lo
                if span > 0 then
                    local u = (tx - lo) % (2 * span)
                    tx = lo + (u <= span and u or 2 * span - u)
                end
            end
            local aim
            for id, br in pairs(b.bricks) do
                if not b.gone[id] and (not aim or math.abs(br.x - tx) < math.abs(aim - tx)) then aim = br.x end
            end
            local off = aim and clamp((aim - tx) / 300, -0.6, 0.6) or 0
            local want = clamp(tx - off * w / 2, b.bx + w / 2, b.bx + b.bw - w / 2)
            if keys then
                local step = num(c.paddle.key_step, 30)
                if want - b.paddle_x > step / 2 then return { "key 39" } end
                if b.paddle_x - want > step / 2 then return { "key 37" } end
                return { "wait 33" }
            end
            return { string.format("move %d %d", math.floor(ax + want + 0.5), math.floor(ay + py)), "wait 33" }
        end
        local r = num(c.mallet.r, 26)
        local br = num(c.ball.r, 16)
        local mx, my = pos(pp, "mallet:you")
        local mid = b.by + b.bh / 2
        local gx, gy = b.bx + b.bw / 2, b.by
        local tx, ty
        if y > mid - br then
            local dx, dy = x - gx, y - gy
            local d = math.max(1, math.sqrt(dx * dx + dy * dy))
            dx, dy = dx / d, dy / d
            -- (Far enough behind it for a run at it: the mallet stops at the middle line.)
            local hx, hy = x + dx * (r + br + 90), y + dy * (r + br + 90)
            local lined = my > y and math.abs((mx - x) * dy - (my - y) * dx) < 10
            if math.sqrt((mx - hx) ^ 2 + (my - hy) ^ 2) < 12 or lined then
                tx, ty = x - dx * 80, y - dy * 80
            elseif my < y - br then
                -- (In front of the puck: round it at the side away from it.)
                local side = mx < x and -1 or 1
                tx, ty = x + side * (r + br + 20), y + r + br + 10
            else
                tx, ty = hx, hy
            end
        else
            tx, ty = clamp(x, b.bx + r, b.bx + b.bw - r), b.by + b.bh - r - 50
        end
        tx = clamp(tx, b.bx + r, b.bx + b.bw - r)
        ty = clamp(ty, mid + r, b.by + b.bh - r)
        return { string.format("move %d %d", math.floor(ax + tx + 0.5), math.floor(ay + ty + 0.5)), "wait 33" }
    end
    return R.solver.play_out(p, decide, 3000)
end

-- Pieces given one at a time (drop mode): each turned, by the Turn button, to the turn of the fewest rows in the fit
-- box that still lies within its width, and dropped over the box's middle; then a wait for them to rest there.
local function stack_answer(p)
    local S = S_of(p)
    if not (S and S.cfg.mode == "drop") then return nil end
    local cfg = S.cfg
    local fx, fy, fw, fh = rect(cfg.fit, { 490, 400, 300, 200 })
    local bx, by, bw, bh = rect(cfg.bounds, { 340, 100, 600, 500 })
    local dims = {}
    for _, st in ipairs(type(p.make.structures) == "table" and p.make.structures or {}) do
        for _, body in ipairs(type(st) == "table" and type(st.bodies) == "table" and st.bodies or {}) do
            if body.id then dims[body.id] = { num(body.w, 2 * num(body.r, 30)), num(body.h, 2 * num(body.r, 30)) } end
        end
    end
    local step = num(cfg.turn_step, 0)
    local ax, ay = R.area.x, R.area.y
    local out = {}
    for _, id in ipairs(S.queue) do
        if S.held[id] then
            local d = dims[id] or { 60, 60 }
            local angle = num(S.held[id].angle, 0)
            local best, turns = nil, 0
            local n = step > 0 and math.max(1, math.floor(360 / step + 0.5)) or 1
            for k = 0, n - 1 do
                local a = math.rad(angle + k * step)
                local w = math.abs(d[1] * math.cos(a)) + math.abs(d[2] * math.sin(a))
                local h = math.abs(d[1] * math.sin(a)) + math.abs(d[2] * math.cos(a))
                if w <= fw and (not best or h < best) then best, turns = h, k end
            end
            out[#out + 1] = string.format("move %d %d", math.floor(ax + fx + fw / 2), math.floor(ay + by + bh / 2))
            out[#out + 1] = "wait " .. (num(cfg.next_ms, 700) + 100)
            for _ = 1, turns do out[#out + 1] = "click puzzle:stack:turn" end
            out[#out + 1] = string.format("move %d %d", math.floor(ax + fx + fw / 2), math.floor(ay + by + bh / 2))
            out[#out + 1] = "wait 100"
            out[#out + 1] = string.format("click %d %d", math.floor(ax + fx + fw / 2), math.floor(ay + by + bh / 2))
            out[#out + 1] = "wait 1500"
        end
    end
    out[#out + 1] = "wait " .. (num(cfg.for_ms, 2000) + 500)
    if cfg.check == "try" and K.solve_target("try") then out[#out + 1] = "click puzzle:try" end
    return out
end

K.presets.ball.solve = function(p) return ball_answer(p) end
K.presets.physics_stack.solve = function(p) return stack_answer(p) end
end
