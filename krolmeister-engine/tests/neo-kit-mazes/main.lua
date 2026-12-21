-- Part of the Krolmeister Project (2019-2026).
-- A test of the kit's steering and maze presets: steer, drive, maze_chase, program_path, stealth, fp_maze and dig.
-- Each panel opens one puzzle; for each preset there is one solved by play, one lost or tried wrong, and one changed
-- (another board, mode or layout) to show that the preset is not a fixed template.

local panels = {}
local function panel(id, label, open)
    local n = #panels
    panels[#panels + 1] = { id = id, label = label, rect = { 20 + (n % 7) * 110, 20 + math.floor(n / 7) * 90, 100, 70 },
        shape = "panel", on_click = open }
end

-- ── steer ───────────────────────────────────────────────────────────────────
-- Arrow keys step the figure 40 points; a wall stands above its way and a hazard patrols above it.
panel("steer", "Steer", function()
    neo.puzzle.steer({ id = "steer", title = "Through the passage", step = 40,
        walls = { { 300, 0, 30, 200 } },
        hazards = { { x = 500, y = 40, w = 40, h = 40, route = { { 500, 40 }, { 500, 120 } }, speed = 100 } } })
end)
-- (A hazard standing in the way: walking into it loses, and the figure is back where it began.)
panel("steer_hit", "Steer hit", function()
    neo.puzzle.steer({ id = "steer_hit", title = "Mind the post", step = 40, hazards = { { x = 300, y = 240, w = 40, h = 40 } } })
end)
-- (Cloth under a needle: the figure follows the pointer along a path; a look of its own.)
panel("steer_path", "Steer path", function()
    neo.puzzle.steer({ id = "steer_path", title = "Sew the seam", mode = "follow", speed = 300, tolerance = 30,
        path = { { 100, 260 }, { 400, 260 }, { 400, 100 } },
        layout = { avatar = { color = "white", label = "+" } } })
end)
-- (The right arrow held: the figure steps on every 150 ms while it is held.)
panel("steer_held", "Steer held", function()
    neo.puzzle.steer({ id = "steer_held", title = "Hold to walk", step = 40, hold_ms = 150 })
end)

-- ── drive ───────────────────────────────────────────────────────────────────
local roads = { { 40, 60, 80, 420 }, { 40, 60, 720, 80 } }
panel("drive", "Drive", function()
    neo.puzzle.drive({ id = "drive", title = "To the harbor", roads = roads, off_road = "block", accel = 50 })
end)
-- (A chaser on a recorded path catches the vehicle as it stands; a gust blows another off the road.)
panel("drive_chase", "Drive chase", function()
    neo.puzzle.drive({ id = "drive_chase", title = "The chase", roads = roads,
        chaser = { path = { { 700, 400, 0 }, { 60, 400, 1200 } } } })
end)
panel("drive_wind", "Drive wind", function()
    neo.puzzle.drive({ id = "drive_wind", title = "Crosswind", roads = roads, off_road = "lose",
        gusts = { { at_ms = 300, x = 300, y = 0 } } })
end)
-- (The destination moved by the layout to the top of the first road.)
panel("drive_moved", "Drive moved", function()
    neo.puzzle.drive({ id = "drive_moved", title = "To the lighthouse", roads = roads, off_road = "block",
        layout = { ["dest:1"] = { x = 40, y = 20 } } })
end)

-- ── maze_chase ──────────────────────────────────────────────────────────────
-- A wall under the top row keeps the pursuer from coming straight down.
panel("chase", "Chase", function()
    neo.puzzle.maze_chase({ id = "chase", title = "Out before it catches you", rows = 3, cols = 5, cell_size = 70,
        walls = { "1:2:s", "1:3:s", "1:4:s", "1:5:s" }, start = "3:1", exit = { "3:3" }, pursuers = { { at = "1:5" } } })
end)
panel("chase_caught", "Chase caught", function()
    neo.puzzle.maze_chase({ id = "chase_caught", title = "Out before it catches you", rows = 3, cols = 5, cell_size = 70,
        walls = { "1:2:s", "1:3:s", "1:4:s", "1:5:s" }, start = "3:1", exit = { "3:3" }, pursuers = { { at = "1:5" } } })
end)
-- (The maze drawn in text rows, the pursuer chasing in time, the arrows moved.)
panel("chase_timed", "Chase timed", function()
    neo.puzzle.maze_chase({ id = "chase_timed", title = "Run", cell_size = 70, turns = false, step_ms = 500,
        maze = { "+-+-+-+-+-+",
                 "|         |",
                 "+ +-+-+-+ +",
                 "|         |",
                 "+ + + + + +",
                 "|         |",
                 "+-+-+-+-+-+" },
        start = "3:1", exit = { "3:3" }, pursuers = { { at = "1:3" } },
        layout = { ["go:right"] = { x = 20, y = 420 } } })
end)

-- ── program_path ────────────────────────────────────────────────────────────
panel("program", "Program", function()
    neo.puzzle.program_path({ id = "program", title = "Light the lamp, reach the goal" })
end)
panel("program_fall", "Program fall", function()
    neo.puzzle.program_path({ id = "program_fall", title = "Light the lamp, reach the goal", fail_text = "It fell." })
end)
-- (Another board: a switch opens a barricade; four forwards at most; the way previewed; Run moved.)
panel("program_switch", "Program switch", function()
    neo.puzzle.program_path({ id = "program_switch", title = "Through the gate", board = { "S.WBG" }, preview = true,
        commands = { "forward", "left" }, counts = { forward = 4 }, layout = { run = { x = 20, y = 300 } } })
end)

-- ── stealth ─────────────────────────────────────────────────────────────────
-- A watcher patrols the middle row, two places of sight; the player crosses it behind the watcher's back.
panel("stealth", "Stealth", function()
    neo.puzzle.stealth({ id = "stealth", title = "Past the guard", start = { "1:1" }, exit = { "5:5" }, range = 2,
        watchers = { { at = "3:5", route = { "3:5", "3:1" } } } })
end)
panel("stealth_seen", "Stealth seen", function()
    neo.puzzle.stealth({ id = "stealth_seen", title = "Past the guard", start = { "1:1" }, exit = { "5:5" }, range = 2,
        watchers = { { at = "3:5", route = { "3:5", "3:1" } } } })
end)
-- (In points: a watcher looking down at the way; the player passes under it behind a hiding place.)
panel("stealth_points", "Stealth points", function()
    neo.puzzle.stealth({ id = "stealth_points", title = "Under the lamp", space = "points", start = { 40, 240 }, step = 20,
        exit = { 720, 220, 60, 80 }, range = 250, cone = 40, hides = { { 300, 220, 200, 70 } },
        watchers = { { x = 380, y = 60, w = 30, h = 30, facing = "S" } } })
end)

-- ── fp_maze ─────────────────────────────────────────────────────────────────
local maze = { "+-+-+-+",
               "|   | |",
               "+ +-+ +",
               "|     |",
               "+-+ +-+",
               "|     |",
               "+-+-+-+" }
panel("fp", "Maze", function()
    neo.puzzle.fp_maze({ id = "fp", title = "The hedge maze", maze = maze, start = "1:1", facing = "S", exit = { "3:2" },
        outs = { "1:3" }, out_text = "Back at the gate.", signs = { ["2:2:E"] = "Exit: turn right" } })
end)
panel("fp_out", "Maze out", function()
    neo.puzzle.fp_maze({ id = "fp_out", title = "The hedge maze", maze = maze, start = "1:1", facing = "S", exit = { "3:2" },
        outs = { "1:3" }, out_text = "Back at the gate." })
end)
-- (Walked by the arrow keys, the map shown, the view moved.)
panel("fp_keys", "Maze keys", function()
    neo.puzzle.fp_maze({ id = "fp_keys", title = "The hedge maze", maze = maze, start = "1:1", facing = "S", exit = { "3:2" },
        show_map = true, x = 560, y = 380, cell_size = 30, layout = { view = { x = 40, y = 90, w = 400, h = 260 } } })
end)
-- (Over the game's own scenes: a scene a place, the puzzle handing over to them as it opens.)
panel("fp_scenes", "Maze scenes", function()
    neo.puzzle.fp_maze({ id = "fp_scenes", title = "The hedge maze", over = "scenes", maze = maze, start = "1:1", facing = "S",
        exit = { "3:2" }, outs = { "1:3" } })
end)
-- (A hidden passage: a switch on the wall ahead opens it; a wrong way out; a pusher that carries the walker on.)
local vault = { "+-+-+-+",
                "|     |",
                "+-+-+-+",
                "|     |",
                "+ +-+-+",
                "|     |",
                "+-+-+-+" }
panel("fp_switch", "Maze switch", function()
    neo.puzzle.fp_maze({ id = "fp_switch", title = "The vault", maze = vault, start = "1:1", facing = "S", exit = { "3:3" },
        outs = { "2:3" }, out_text = "A draft pushes you back.",
        switches = { ["1:1:S"] = { open = { "1:1:S" }, flag = "passage_open" } } })
end)
panel("fp_push", "Maze pusher", function()
    neo.puzzle.fp_maze({ id = "fp_push", title = "The vault", maze = vault, start = "1:1", facing = "S", exit = { "3:3" },
        show_map = true, x = 560, y = 380, cell_size = 30, use_label = "Pull",
        switches = { ["1:1:S"] = { open = { "1:1:S" }, toggle = false } },
        pushers = { ["2:2"] = { to = "3:3", facing = "E" } }, layout = { ["fp:use"] = { x = 40, y = 440 } } })
end)

-- ── dig ─────────────────────────────────────────────────────────────────────
panel("dig", "Dig", function()
    neo.puzzle.dig({ id = "dig", title = "Where X marks the spot", rows = 4, cols = 4, spots = { "3:2" }, pile = "next",
        pile_dir = "E", marks = { ["1:4"] = "Rock" } })
end)
panel("dig_lose", "Dig lose", function()
    neo.puzzle.dig({ id = "dig_lose", title = "Two digs", rows = 4, cols = 4, spots = { "3:2" }, digs = 2 })
end)
-- (Paces and bearings from a landmark, eight bearings.)
panel("dig_walk", "Dig walk", function()
    neo.puzzle.dig({ id = "dig_walk", title = "Three paces south, two east", prompt = "From the old oak: three paces south, two east.",
        mode = "walk", bearings = 8, rows = 5, cols = 5, cell_size = 50, y = 80, start = "1:1", spots = { "4:3" },
        marks = { ["1:1"] = "Oak" } })
end)

neo.scene("room", {
    description = "A test room: each panel opens a steering or maze puzzle.",
    color = "night",
    places = panels,
})
