-- Part of the Krolmeister Project (2019-2026).
-- A test of the ball and physics presets (33_preset_ball.lua): each panel opens one sample. The tables of `ball`
-- (pachinko, mini golf, skee-ball, bricks, air hockey), `drop_machine` and `physics_stack`, each as it comes, and
-- with its parts moved, its looks changed or its rules set otherwise.

local samples = {
    -- pachinko: three balls, 20 to score
    { "pachinko", function() neo.puzzle.ball({ id = "pachinko", title = "Pachinko", shots = 3, target = 60 }) end },
    -- pachinko lost: one ball, a score out of reach, one try
    { "pachinko_lose", function()
        neo.puzzle.ball({ id = "pachinko_lose", title = "Pachinko", shots = 1, target = 1000, tries = 1 })
    end },
    -- mini golf as it comes
    { "golf", function() neo.puzzle.ball({ id = "golf", title = "Mini golf", table = "mini_golf" }) end },
    -- mini golf changed: the hole moved to the left, a bumper in the way, the ball restyled, two strokes allowed
    { "golf_moved", function()
        neo.puzzle.ball({ id = "golf_moved", title = "Mini golf", table = "mini_golf", shots = 2,
            holes = { { x = 440, y = 200, r = 18, win = true, color = "plum" } },
            obstacles = { { x = 640, y = 300, w = 24, h = 200, color = "steel" } },
            ball = { color = "orange" }, layout = { ["hole:1"] = { label = "Flag" } } })
    end },
    -- mini golf lost: one stroke, one try
    { "golf_lose", function()
        neo.puzzle.ball({ id = "golf_lose", title = "Mini golf", table = "mini_golf", shots = 1, tries = 1 })
    end },
    -- skee-ball: two balls, 30 to score
    { "skee", function() neo.puzzle.ball({ id = "skee", title = "Skee-ball", table = "skee_ball", shots = 2, target = 30 }) end },
    -- skee-ball in two rounds, each with its own target
    { "skee_rounds", function()
        neo.puzzle.ball({ id = "skee_rounds", title = "Skee-ball", table = "skee_ball", shots = 1, rounds = 2,
            targets = { 30, 40 }, readouts = { "score", "balls", "round" } })
    end },
    -- bricks: one column of three bricks over the paddle, served straight up
    { "bricks", function()
        neo.puzzle.ball({ id = "bricks", title = "Bricks", table = "bricks", serve_angle = 0,
            brick_grid = { rows = 3, cols = 1, x = 608, y = 110, w = 64, h = 22, gap = 6 } })
    end },
    -- bricks lost: one life, one try
    { "bricks_lose", function()
        neo.puzzle.ball({ id = "bricks_lose", title = "Bricks", table = "bricks", lives = 1, tries = 1 })
    end },
    -- bricks by keys: the paddle moved with the arrow keys and served with the space bar; a brick of two hits
    { "bricks_keys", function()
        neo.puzzle.ball({ id = "bricks_keys", title = "Bricks", table = "bricks", serve_angle = 0,
            paddle = { control = "keys", x = 520 },
            brick_grid = { rows = 0 }, bricks = { { x = 640, y = 150, w = 80, h = 24, hits = 2, color = "plum" } } })
    end },
    -- air hockey: first to one goal, against an opponent that stands in its goal
    { "hockey", function()
        neo.puzzle.ball({ id = "hockey", title = "Air hockey", table = "air_hockey", points = 1, opponent = { speed = 0 } })
    end },
    -- air hockey lost: the opponent scores while the player stands back
    { "hockey_lose", function()
        neo.puzzle.ball({ id = "hockey_lose", title = "Air hockey", table = "air_hockey", points = 1, tries = 1,
            opponent = { speed = 400 } })
    end },
    -- air hockey changed: an opponent that moves (slower, from a home by the right wall), and an outcome table as
    -- the match is lost (words said, a flag set, begun again)
    { "hockey2", function()
        neo.puzzle.ball({ id = "hockey2", title = "Air hockey", table = "air_hockey", points = 1, tries = 1,
            opponent = { speed = 150, home = { 800, 110 } },
            lose_outcome = { say = "Beaten at the table.", flag = "hockey_beaten", reset = true } })
    end },
    -- air hockey, the outcome table: the opponent at full speed scores while the player stands back
    { "hockey_lose2", function()
        neo.puzzle.ball({ id = "hockey_lose2", title = "Air hockey", table = "air_hockey", points = 1, tries = 1,
            opponent = { speed = 400 }, lose_outcome = { say = "Beaten at the table.", flag = "hockey_beaten", reset = true } })
    end },
    -- the drop machine: five tokens, 50 to score
    { "drop", function() neo.puzzle.drop_machine({ id = "drop", title = "Token drop", target = 30, shots = 3 }) end },
    -- the drop machine changed: a sweeping dropper, the cases moved and scored otherwise, a funnel
    { "drop_sweep", function()
        neo.puzzle.drop_machine({ id = "drop_sweep", title = "Token drop", chooser = "sweep", sweep_speed = 300,
            shots = 2, target = 40, pin_grid = { rows = 0 },
            obstacles = { { x = 560, y = 380, shape = "polygon", points = { -80, -10, 40, 30, -80, 30 }, color = "steel" } },
            holes = { { id = "case:low", x = 540, y = 595, w = 196, h = 50, score = 10 },
                      { id = "case:high", x = 740, y = 595, w = 196, h = 50, score = 40, color = "teal" } } })
    end },
    -- the drop machine lost: one token, no chance, one try
    { "drop_lose", function()
        neo.puzzle.drop_machine({ id = "drop_lose", title = "Token drop", shots = 1, target = 1000, tries = 1 })
    end },
    -- a stack of three pieces dragged into the box
    { "stack", function() neo.puzzle.physics_stack({ id = "stack", title = "Fit the boxes" }) end },
    -- pieces given one at a time, turned and dropped
    { "stack_drop", function()
        neo.puzzle.physics_stack({ id = "stack_drop", title = "Drop and turn", mode = "drop", for_ms = 1000,
            pieces = { { w = 60, h = 200, color = "red" }, { w = 100, h = 100, color = "green" } },
            fit = { 530, 420, 220, 180 } })
    end },
    -- the stack judged by Try: tried at once, it is wrong, and one try loses it
    { "stack_try", function()
        neo.puzzle.physics_stack({ id = "stack_try", title = "Fit the boxes", check = "try", tries = 1 })
    end },
}

local places = {}
for i, s in ipairs(samples) do
    local col, row = (i - 1) % 6, math.floor((i - 1) / 6)
    places[#places + 1] = { id = s[1], label = s[1], rect = { 30 + col * 205, 80 + row * 130, 190, 100 }, shape = "panel",
        on_click = s[2] }
end

neo.scene("room", {
    description = "A test room: each panel opens a ball or physics puzzle.",
    color = "night",
    places = places,
})
