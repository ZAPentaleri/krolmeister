-- Part of the Krolmeister Project (2019-2026). MIT license.
-- The nights: the music box at one (Nights 1 and 2), Gus in the hall, and Night 3's race to the workshop: the
-- countdown, the Clerk's feet, the dumbwaiter's counterweight, and losing the race.

local F, V = neo.flag, neo.var
local function say(t) neo.say("player", t) end
local function G(t) return { "gus", t } end
local function M(t) return { "player", t } end
local function N(t) return { "narrator", t } end
local function J(t) return { "julian", t } end

-- ── Night 1 ─────────────────────────────────────────────────────────────────
neo.conversation("gus_night1", {
    with = "gus", start = "hello",
    nodes = { hello = {
        set = { n1_gus = true },
        say = { N("[A flashlight swings across the hall.]"), G("Who's that? Oh. The guest. You gave me a turn."),
            M("Did you hear the music?"), G("I heard nothing and I'm going to bed. Old houses talk. Don't answer them.") },
    } },
})

-- ── P6: the box at one ──────────────────────────────────────────────────────
function L.box_playing() return L.is("night2") and F.n2_box_open and not F.n2_recorded end

function L.parlor_entered()
    if L.is("night1") and not F.n1_done then
        neo.sound("sounds/lid.wav")
        neo.say("narrator", "[The music stops. A lid clicks shut.]")
        say("The music box. But no one's here.")
        neo.sound("sounds/footsteps.wav")
        neo.say("narrator", "[Footsteps, inside the wall.]")
        say("Inside the wall. That's not mice. Mice don't wear shoes.")
        L.mark("n1_done")
    elseif L.is("night2") and not F.n2_box_open then
        F.n2_box_open = true
        neo.clock.set(3, "01:00")
        neo.sound("sounds/strike.wav")
        neo.say("narrator", "[The clock strikes one. The box's lid swings open.]")
        neo.say("narrator", "[The music box plays a rising-and-falling call, six notes.]")
        say("It opened itself. I have to get this.")
    end
    -- (The box plays its call over and over until it is recorded.)
    if L.box_playing() and not neo.playing(4) then neo.sound("sounds/musicbox-tune.wav", { loop = true, channel = 4, volume = 70 }) end
end

function L.record_box()
    neo.sound("sounds/camera.wav")
    say("Recording. The pins, the tune, everything.")
    L.mark("n2_recorded")
    neo.stop_sound(4)
    neo.sound("sounds/musicbox-tune.wav")
    neo.say("narrator", "[One last time, and the lid closes.]")
    neo.sound("sounds/footsteps.wav")
    neo.say("narrator", "[Footsteps in the wall, going down.]")
    say("Not a ghost. A someone. Going downstairs.")
end

-- ── Night 3: Gus, and the race begins ───────────────────────────────────────
neo.conversation("gus_night3", {
    with = "gus", start = "hello", sketch = true,
    nodes = { hello = {
        say = { N("[Gus stands in the study, his flashlight shaking.]"),
            G("Someone was in here! I put my light on him and he went into the wall!"),
            G("Into the wall, I tell you!"),
            M("Not a ghost, Gus. There's a passage. Did you see his face?"),
            G("Tall. Coat. Moved like he owned the place."),
            N("[From upstairs: chink. Chink. Someone's chiseling brick.]"),
            G("That's the attic stairs! I'll fetch Mrs. Oakes. She'll want to see this."),
            N("[Gus hurries out.]"),
            M("He's breaking into the workshop. Not if I get there first.") },
        run = function() neo.sound("sounds/chisel.wav") end,
    } },
    on_end = function()
        F.race_started = true
        neo.countdown.start({ ms = L.RACE_MS, on_end = "race_lost", play = true })
        neo.timer.start("race_tick", 1000, 1000, { play = true })
    end,
})

-- Each second of the race: the chisel every twenty seconds, and a brick at five minutes and one minute left.
-- (The seconds gone are read from the countdown, so that nothing in the game's state counts them.)
neo.on("race_tick", function()
    if neo.option("no_timers") then return end
    local left = neo.countdown.left()
    if not left then return end
    local gone = math.floor((L.RACE_MS - left) / 1000 + 0.5)
    if gone > 0 and gone % 20 == 0 then neo.sound("sounds/chisel.wav", { volume = 50 }) end
    if left <= 5 * 60000 and not F.race_five then
        F.race_five = true
        neo.sound("sounds/brick.wav")
        neo.say("narrator", "[A brick falls with a thump upstairs.]")
    end
    if left <= 60000 and not F.race_one then
        F.race_one = true
        neo.sound("sounds/brick.wav")
        neo.say("narrator", "[Bricks crumbling. Light through the dust.]")
    end
end)

neo.on("race_lost", function()
    neo.timer.stop("race_tick")
    neo.talk("too_late")
end)
neo.conversation("too_late", {
    with = "julian", start = "fall", sketch = false,
    nodes = { fall = { say = { N("[The last bricks fall.]"), J("Ha! At last!") }, run = function() neo.sound("sounds/crash.wav") end } },
    on_end = function() neo.lose("Too Late. Julian reached the workshop first.") end,
})

-- ── P8: the Clerk's feet ────────────────────────────────────────────────────
local MARKS = { "sun", "moon", "star", "heart" }   -- (top, right, bottom, left of the shaft)
local SHAFT_X, SHAFT_Y = 640, 324

function L.clerk_works()
    neo.puzzle.custom({
        id = "clerk",
        title = "The Clerk's works",
        picture = "pictures/clerk-back.png",
        draw = function(p, draw)
            if F.cam_fitted then
                local a = (V.cam_dir or 0) * math.pi / 2
                local dx, dy = math.sin(a), -math.cos(a)
                local tx, ty = SHAFT_X + dx * 94, SHAFT_Y + dy * 94
                draw.circle(SHAFT_X, SHAFT_Y, 43, "brass")
                draw.line(SHAFT_X, SHAFT_Y, tx, ty, "brass", 36)
                -- (The notch: a V cut into the cam's point.)
                local px, py = -dy, dx
                draw.line(tx + px * 16, ty + py * 16, SHAFT_X + dx * 72, SHAFT_Y + dy * 72, { 40, 30, 20 }, 5)
                draw.line(tx - px * 16, ty - py * 16, SHAFT_X + dx * 72, SHAFT_Y + dy * 72, { 40, 30, 20 }, 5)
                draw.text(neo.text("The notch points at the {mark}.", { mark = neo.text(MARKS[(V.cam_dir or 0) + 1]) }), 40, 632, 1200, 34, 22, "white", 0, true)
            else
                draw.text("A bare shaft.", 40, 632, 1200, 34, 22, "white", 0, true)
            end
            draw.spot("shaft", SHAFT_X - 104, SHAFT_Y - 104, 208, 208, function()
                local held = neo.hand()
                if not F.cam_fitted then
                    if held ~= "cam" then return say("A bare shaft. The cam fits here, I bet.") end
                    neo.take("cam")
                    F.cam_fitted = true
                    V.cam_dir = 2
                    neo.sound("sounds/click.wav")
                    return say("It fits. The notch points at the star.")
                end
                if held then neo.hand(false) end
                V.cam_dir = ((V.cam_dir or 0) + 1) % 4
                neo.sound("sounds/click.wav")
            end)
            draw.spot("keyhole", 593, 526, 94, 94, function()
                if neo.hand() ~= "clerk_key" then return say("The Clerk's keyhole. Beatrice's key should fit.") end
                neo.hand(false)
                if not F.cam_fitted then return say("If I wind him now he'll only spin. The shaft's bare.") end
                neo.sound("sounds/whir.wav")
                if (V.cam_dir or 0) == 0 then
                    neo.say("narrator", "[The Clerk marches straight across the rug, ten tidy steps.]")
                    say("He walks!")
                    F.clerk_fixed = true
                    L.mark("clerk_tested")
                    p.solve()
                else
                    neo.say("narrator", "[The Clerk walks in a slow circle, and stops.]")
                    say("Round in circles. The note said notch to the sun.")
                end
            end)
        end,
    })
end

-- ── P9: the dumbwaiter ──────────────────────────────────────────────────────
local LEVELS = { [0] = { "KITCHEN", 540 }, [1] = { "PANTRY", 369 }, [2] = { "ATTIC", 198 } }
local WEIGHTS = { 1, 2, 4, 8 }

local function box_weight()
    local w = 0
    for _, n in ipairs(WEIGHTS) do if V["w" .. n] then w = w + n end end
    return w
end

function L.load_clerk()
    if not L.car_here() then return say("The car's not down here.") end
    neo.take("clerk")
    F.clerk_in_car = true
    say("In you go. Seven pounds of clerk.")
end

function L.dumbwaiter()
    if not F.car_down then return say("The crank won't budge. The brake's held somewhere above.") end
    neo.puzzle.custom({
        id = "dumbwaiter",
        title = "The dumbwaiter",
        prompt = "WEIGH YOUR LOAD AND MATCH IT HERE.",
        color = { 30, 30, 38 },
        -- (Its answer for the editor's Check solvable: the car brought down empty and the Clerk loaded, where he is
        -- carried; the box made to weigh the load; then up to the attic.)
        solve = function()
            local out, level, on = {}, V.car_level or 0, {}
            for _, n in ipairs(WEIGHTS) do on[n] = V["w" .. n] and true or false end
            local function weigh(load)
                for _, n in ipairs(WEIGHTS) do
                    local want = math.floor(load / n) % 2 == 1
                    if on[n] ~= want then
                        out[#out + 1] = "click puzzle:w" .. n
                        on[n] = want
                    end
                end
            end
            local load = F.clerk_in_car and 7 or 0
            if load == 0 then
                if not neo.has("clerk") then return nil end
                weigh(0)
                for _ = 1, level do out[#out + 1] = "click puzzle:down" end
                level = 0
                out[#out + 1] = "click item:clerk"
                out[#out + 1] = "click puzzle:car"
                load = 7
            end
            weigh(load)
            for _ = level + 1, 2 do out[#out + 1] = "click puzzle:up" end
            return out
        end,
        draw = function(p, draw)
            -- The shaft and its three floors, the car at its floor.
            draw.fill(80, 162, 340, 468, { 16, 16, 20 })
            draw.frame(80, 162, 340, 468, "steel", 3)
            for lvl = 0, 2 do
                draw.line(80, LEVELS[lvl][2] + 54, 420, LEVELS[lvl][2] + 54, "steel", 2)
                draw.text(LEVELS[lvl][1], 430, LEVELS[lvl][2] + 38, 180, 32, 18, "silver", -1, false)
            end
            local level = V.car_level or 0
            local cy = LEVELS[level][2] - 32
            draw.fill(140, cy, 220, 83, "wood")
            draw.frame(140, cy, 220, 83, { 60, 40, 24 }, 3)
            draw.text(F.clerk_in_car and "The Clerk" or "(empty)", 140, cy, 220, 83, 20, "cream", 0, false)
            if level == 0 then
                draw.spot("car", 140, cy, 220, 83, function()
                    if neo.hand() == "clerk" then return L.load_clerk() end
                    say(F.clerk_in_car and "The Clerk sits in the car, hands folded." or "An empty car.")
                end)
            end
            -- The counterweight box and its four weights.
            draw.text(neo.text("Counterweight box: {weight} lb", { weight = box_weight() }), 600, 162, 400, 34, 22, "cream", -1, true)
            for i, n in ipairs(WEIGHTS) do
                local on = V["w" .. n]
                draw.button("w" .. n, 600, 214 + (i - 1) * 76, 340, 56, neo.text(on and "{weight} lb weight: in" or "{weight} lb weight: out", { weight = n }), function()
                    V["w" .. n] = not on or nil
                    neo.sound("sounds/clink.wav")
                end)
            end
            -- The crank.
            local function crank(dir)
                local to = level + dir
                if to < 0 or to > 2 then return say(dir > 0 and "The car's at the top." or "The car's at the bottom.") end
                local w, load = box_weight(), F.clerk_in_car and 7 or 0
                if w < load then
                    neo.sound("sounds/creak.wav")
                    return neo.say("narrator", "[The rope creaks. The car won't budge.]")
                end
                if w > load then
                    neo.sound("sounds/creak.wav")
                    return neo.say("narrator", "[The car lurches. Margo grabs the brake and eases it back.]")
                end
                V.car_level = to
                neo.sound("sounds/crank.wav")
                neo.say("narrator", dir > 0 and "[The car rises a floor.]" or "[The car sinks a floor.]")
                if to == 2 and F.clerk_in_car then
                    F.clerk_in_car = nil
                    neo.sound("sounds/footsteps.wav")
                    neo.say("narrator", "[Ticking footsteps cross the ceiling. A latch. A thud, one floor up.]")
                    say("The pantry!")
                    L.mark("ladder_down")
                    p.solve()
                end
            end
            draw.button("up", 1000, 214, 220, 56, "Crank UP", function() crank(1) end)
            draw.button("down", 1000, 290, 220, 56, "Crank DOWN", function() crank(-1) end)
            draw.text(neo.text("Dial: {floor}", { floor = neo.text(LEVELS[level][1]) }), 1000, 372, 240, 34, 22, "cream", -1, false)
        end,
    })
end
