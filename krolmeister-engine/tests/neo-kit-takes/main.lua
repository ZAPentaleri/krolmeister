-- Part of the Krolmeister Project (2019-2026).
-- A test of the kit's takes: one base puzzle (`make`) for each take, opened from a panel of its own. Each puzzle has
-- a Done spot that solves it when its parts are as the script leaves them (else a wrong try), and counts the events
-- its takes raise in variables (`<event>s`, and `last_<event>` for the part).

-- Counts an event in the variables: how many (`<event>s`) and the last part (`last_<event>`), and a route's nodes.
local function watch(p, event)
    p.kit.on[event] = p.kit.on[event] or {}
    table.insert(p.kit.on[event], function(_, _, id, data)
        neo.var[event .. "s"] = (neo.var[event .. "s"] or 0) + 1
        neo.var["last_" .. event] = id
        if type(data) == "table" and type(data.path) == "table" then neo.var.route = table.concat(data.path, ",") end
        if type(data) == "table" and data.done then neo.var.entered = data.text end
    end)
end

local function watching(...)
    local events = { ... }
    return function(p) for _, e in ipairs(events) do watch(p, e) end end
end

local function done(check)
    return { id = "done", x = 680, y = 440, w = 100, h = 40, color = "green", label = "Done",
        act = function(p) if check(p) then p.solve() else p.wrong("Not yet.") end end }
end

local function cell(id, x, y, more)
    local t = { id = id, x = x, y = y, w = 80, h = 80, color = "stone", label = id }
    for k, v in pairs(more or {}) do t[k] = v end
    return t
end

local puzzles = {}

-- press: a bell that marks short and long presses, a sticky lamp.
puzzles.press = function()
    neo.puzzle.make({ id = "press", title = "Press", enter = watching("press", "long_press", "release"),
        parts = {
            cell("bell", 100, 150, { takes = { { take = "press", long_ms = 500, durations = true } } }),
            cell("lamp", 300, 150, { takes = { { take = "press", press = "sticky" } } }),
        },
        spots = { done(function(p) return p.value("bell", "marks") == ".-" end) } })
end

-- toggle: two switches by the puzzle's takes (a selector list), one that latches; the first moved by the layout,
-- with a look of its own when lit.
puzzles.toggle = function()
    neo.puzzle.make({ id = "toggle", title = "Toggle", enter = watching("toggle"),
        parts = { cell("sw:1", 100, 150), cell("sw:2", 200, 150),
            cell("sw:3", 300, 150, { takes = { { take = "toggle", latch = true, states = { "off", "on" }, show = "selected" } } }) },
        takes = { { take = "toggle", parts = { "sw:1", "sw:2" } } },
        layout = { ["sw:1"] = { x = 500, y = 300, looks = { lit = { color = "yellow" } } } },
        spots = { done(function(p) return p.value("sw:1") == true and p.value("sw:2") == false and p.value("sw:3") == "on" end) } })
end

-- cycle: a dial of letters by halves, a dial of numbers (its own allowed values, stopping at the ends) by left and
-- right clicks with a button that steps it, and a drum turned by dragging.
puzzles.cycle = function()
    neo.puzzle.make({ id = "cycle", title = "Cycle", enter = watching("step"),
        parts = {
            cell("dial:1", 100, 150, { show = "value", takes = { { take = "cycle", values = { "A", "B", "C" }, areas = "halves" } } }),
            cell("dial:2", 300, 150, { value = 1, allowed = { 1, 2, 3, 4 }, wrap = false, show = "value",
                takes = { { take = "cycle", areas = "right_click" } } }),
            cell("up:2", 300, 250, { h = 40, label = "+", takes = { { take = "cycle", target = "dial:2" } } }),
            cell("dial:3", 500, 150, { value = 0, show = "value", takes = { { take = "cycle", drag_to_turn = true, drag_step = 30 } } }),
        },
        spots = { done(function(p) return p.value("dial:1") == "C" and p.value("dial:2") == 3 and p.value("dial:3") == 2 end) } })
end

-- rotate: a tile turned by clicks, a wheel of eight steps turned by a knob with a plate riding on it, a lever turned
-- by dragging.
puzzles.rotate = function()
    neo.puzzle.make({ id = "rotate", title = "Rotate", enter = watching("rotate"),
        parts = {
            cell("tile", 100, 150, { takes = { "rotate" } }),
            cell("wheel", 300, 150, { takes = { { take = "rotate", steps = 8, by = "knob", knob = "knob" } } }),
            cell("knob", 300, 250, { h = 40 }),
            cell("plate", 300, 320, { takes = { { take = "rotate", by = "right_click", turntable = "wheel" } } }),
            cell("lever", 500, 150, { takes = { { take = "rotate", by = "drag" } } }),
        },
        spots = { done(function(p)
            return p.value("tile", "angle") == 270 and p.value("wheel", "angle") == 45 and p.value("plate", "angle") == 45
                and p.value("lever", "angle") == 90
        end) } })
end

-- drag: a piece that stays where it is let go (its home moved by the layout), one snapped to a grid, one that goes
-- home, within bounds.
puzzles.drag = function()
    neo.puzzle.make({ id = "drag", title = "Drag", enter = watching("move"),
        parts = {
            cell("piece:1", 40, 100, { w = 40, h = 40, takes = { "drag" } }),
            cell("piece:2", 40, 200, { w = 40, h = 40, takes = { { take = "drag", snap_to = "grid", grid = { 0, 0, 50, 50 } } } }),
            cell("piece:3", 40, 300, { w = 40, h = 40, takes = { { take = "drag", ["return"] = "home", bounds = { 0, 0, 400, 400 } } } }),
        },
        layout = { ["piece:1"] = { x = 100, y = 100 } },
        spots = { done(function(p)
            return p.value("piece:1", "x") == 380 and p.value("piece:2", "x") == 300 and p.value("piece:2", "y") == 250
                and p.value("piece:3", "x") == nil
        end) } })
end

-- drop: pieces by kind dragged into slots: one takes red only, one swaps, a bin uses pieces up.
puzzles.drop = function()
    local function piece(id, y, kind, color)
        return { id = id, x = 40, y = y, w = 50, h = 50, color = color, kind = kind, label = kind,
            takes = { { take = "drag", ["return"] = "home" } } }
    end
    neo.puzzle.make({ id = "drop", title = "Drop", enter = watching("drop"),
        parts = {
            piece("piece:r", 100, "red", "red"), piece("piece:b", 200, "blue", "blue"), piece("piece:g", 300, "green", "green"),
            cell("slot:1", 300, 100, { takes = { { take = "drop", accepts = { "red", "blue" } } } }),
            cell("slot:2", 300, 250, { takes = { { take = "drop", swap = true } } }),
            cell("bin", 500, 250, { takes = { { take = "drop", consume = true, capacity = 9, accepts = { "green" } } } }),
        },
        spots = { done(function(p)
            return p.value("slot:1", "holds") == "piece:b" and p.value("slot:2", "holds") == "piece:r" and p.value("bin", "count") == 1
        end) } })
end

-- pick: a piece picked into the hand and put in a slot, a jar that gives two beans, a slot for beans.
puzzles.pick = function()
    neo.puzzle.make({ id = "pick", title = "Pick", enter = watching("pick", "drop"),
        parts = {
            cell("piece:1", 40, 100, { w = 50, h = 50, kind = "gem", takes = { "pick" } }),
            cell("piece:2", 40, 200, { w = 50, h = 50, kind = "gem", takes = { "pick" } }),
            cell("jar", 40, 300, { kind = "bean", takes = { { take = "pick", from = "source", count = 2 } } }),
            cell("slot:1", 300, 100, { takes = { "drop" } }),
            cell("slot:2", 300, 250, { takes = { { take = "drop", capacity = 3, accepts = { "bean" } } } }),
            cell("slot:3", 500, 100, { takes = { "drop" } }),
        },
        spots = { done(function(p)
            return p.value("slot:1", "holds") == "piece:1" and p.value("slot:2", "holds") == "bean,bean" and p.value("slot:3", "count") ~= 1
        end) } })
end

-- slide: three tiles in a frame of four places (one gap) along x, and two bars along y that slide until stopped and
-- push each other.
puzzles.slide = function()
    local frame = { 100, 100, 320, 80 }
    neo.puzzle.make({ id = "slide", title = "Slide", enter = watching("move"),
        parts = {
            cell("tile:1", 100, 100), cell("tile:2", 180, 100), cell("tile:3", 260, 100),
            cell("bar:1", 500, 100, { h = 40 }), cell("bar:2", 500, 140, { h = 40 }),
        },
        takes = { { take = "slide", parts = "tile:*", axis = "x", bounds = frame },
            { take = "slide", parts = "bar:*", axis = "y", distance = "until_stopped", pushes = true, bounds = { 500, 100, 80, 300 } } },
        spots = { done(function(p)
            return p.value("tile:3", "x") == 340 and p.value("tile:1", "x") == 180 and p.value("bar:2", "y") == 140
                and p.value("bar:1", "y") == 100
        end) } })
end

-- connect: three on the left joined to three on the right, one to one, no crossing; links come apart on a wrong try.
puzzles.connect = function()
    local parts = {}
    for i = 1, 3 do
        parts[#parts + 1] = cell("left:" .. i, 100, 60 + i * 100, { w = 60, h = 60 })
        parts[#parts + 1] = cell("right:" .. i, 500, 60 + i * 100, { w = 60, h = 60 })
    end
    neo.puzzle.make({ id = "connect", title = "Connect", enter = watching("connect"), parts = parts,
        takes = { { take = "connect", parts = { "left:*", "right:*" }, from = "left:*", to = "right:*", cross = false, keep_on_wrong = false } },
        spots = { done(function(p)
            return p.value("left:1", "joined") == "right:1" and p.value("left:2", "joined") == "right:2" and p.value("left:3", "joined") == "right:3"
        end) } })
end

-- draw_path: four nodes, linked 1-2, 2-3, 3-4 and 1-3; the route starts on node 1 and may step back once.
puzzles.path = function()
    neo.puzzle.make({ id = "path", title = "Path", enter = watching("path"),
        parts = { cell("node:1", 100, 100, { w = 60, h = 60 }), cell("node:2", 300, 100, { w = 60, h = 60 }),
            cell("node:3", 300, 300, { w = 60, h = 60 }), cell("node:4", 500, 300, { w = 60, h = 60 }) },
        takes = { { take = "draw_path", parts = "node:*", links = { { "node:1", "node:2" }, { "node:2", "node:3" }, { "node:3", "node:4" },
            { "node:1", "node:3" } }, start = "node:1", undo = 1 } },
        spots = { done(function(p) return table.concat(p.path_drawn(), ",") == "node:1,node:2,node:3,node:4" end) } })
end

-- type: a field of four digits typed on the keyboard, and a field of letters typed on the screen's keys.
puzzles.type = function()
    neo.puzzle.make({ id = "type", title = "Type", enter = watching("type"),
        parts = {
            cell("field:1", 100, 80, { w = 200, h = 40, show = "value", takes = { { take = "type", length = 4, mask = "digits" } } }),
            cell("field:2", 400, 80, { w = 200, h = 40, show = "value", takes = { { take = "type", keyboard = "onscreen", case = "lower" } } }),
        },
        spots = { done(function(p) return p.value("field:1") == "1234" and p.value("field:2") == "ca" end) } })
end

-- hold: a gauge that fills while held and keeps it, and one that drains when let go.
puzzles.hold = function()
    neo.puzzle.make({ id = "hold", title = "Hold", enter = watching("hold"),
        parts = {
            cell("gauge:1", 100, 150, { show = "value", takes = { { take = "hold", rate = 100, max = 50 } } }),
            cell("gauge:2", 300, 150, { show = "value", takes = { { take = "hold", rate = 200, release = "drain", drain = 100 } } }),
        },
        spots = { done(function(p) return p.value("gauge:1") == 50 and p.value("gauge:2") == 0 end) } })
end

-- hover: a detector that lights within 100 points of its middle.
puzzles.hover = function()
    neo.puzzle.make({ id = "hover", title = "Hover", enter = watching("hover"),
        parts = { cell("detector", 360, 210, { takes = { { take = "hover", radius = 100 } } }) },
        spots = { done(function(p) return (neo.var.hovers or 0) >= 2 end) } })
end

-- key: a dial stepped by the arrow keys, a lamp pressed by space, a block slid by the arrow keys.
puzzles.key = function()
    neo.puzzle.make({ id = "key", title = "Key", enter = watching("key", "press"),
        parts = {
            cell("dial", 100, 150, { value = 0, allowed = { 0, 1, 2, 3 }, show = "value",
                takes = { "cycle", { take = "key", keys = { right = "next", left = "prev" } } } }),
            cell("lamp", 300, 150, { takes = { { take = "press", press = "sticky" }, { take = "key", keys = { space = "press" } } } }),
            cell("block", 500, 150, { w = 40, h = 40,
                takes = { { take = "slide", step = 40 }, { take = "key", keys = { down = "down", up = "up" } } } }),
        },
        spots = { done(function(p) return p.value("dial") == 3 and p.value("block", "y") == 230 end) } })
end

-- held keys: a block that steps again every 200 ms while Down is held, and one that steps once a press.
puzzles.held = function()
    neo.puzzle.make({ id = "held", title = "Held", enter = watching("key"),
        parts = {
            cell("block:1", 100, 100, { w = 40, h = 40,
                takes = { { take = "slide", step = 40 }, { take = "key", keys = { down = "down" }, hold_ms = 200 } } }),
            cell("block:2", 300, 100, { w = 40, h = 40,
                takes = { { take = "slide", step = 40 }, { take = "key", keys = { down = "down" } } } }),
        },
        spots = { done(function(p) return p.value("block:1", "y") == 260 and p.value("block:2", "y") == 180 end) } })
end

-- pressed look: a piece dragged to a new place and drawn a little lower and to the right while pressed.
puzzles.pressed = function()
    neo.puzzle.make({ id = "pressed", title = "Pressed",
        parts = { cell("piece", 100, 100, { w = 40, h = 40, takes = { "drag" }, looks = { pressed = { offset = { 2, 3 } } } }) },
        spots = { done(function(p) return p.value("piece", "x") == 280 end) } })
end

-- zoom: a view zoomed by the wheel between 1 and 2.
puzzles.zoom = function()
    neo.puzzle.make({ id = "zoom", title = "Zoom", enter = watching("move"),
        parts = { cell("view", 100, 100, { w = 300, h = 200, takes = { { take = "pan", size = { 600, 400 }, zoom_max = 2 } } }) },
        spots = { done(function(p) return p.value("view", "zoom") == 1.6 end) } })
end

-- pan: a view of a picture twice its size, dragged about.
puzzles.pan = function()
    neo.puzzle.make({ id = "pan", title = "Pan", enter = watching("move"),
        parts = { cell("view", 100, 100, { w = 300, h = 200, takes = { { take = "pan", size = { 600, 400 } } } }) },
        spots = { done(function(p) return p.value("view", "x") == 100 and p.value("view", "y") == 50 end) } })
end

-- aim: a throw charged over a second.
puzzles.aim = function()
    neo.puzzle.make({ id = "aim", title = "Aim", enter = watching("aim"),
        parts = { cell("thrower", 300, 200, { takes = { { take = "aim", charge_ms = 1000, wobble = 0 } } }) },
        spots = { done(function(p) return p.value("thrower", "power") == 100 and (neo.var.aims or 0) == 1 end) } })
end

-- Takes over structures: pieces of a 2 by 3 grid slid into the empty cells beside them.
puzzles.board = function()
    neo.puzzle.make({ id = "board", title = "Board", enter = watching("move"),
        structures = { { kind = "grid", rows = 2, cols = 3, cell_size = 70, x = 200, y = 150,
            pieces = { { kind = "red", color = "red", at = "cell:1:1" }, { kind = "blue", color = "blue", at = "cell:2:3" } } } },
        takes = { { take = "slide", parts = "piece:*" } },
        spots = { done(function(p) return p.where("piece:1") == "cell:1:2" and p.where("piece:2") == "cell:2:2" end) } })
end

-- Takes over structures: three slots of one piece each, a piece dragged to a slot, a well's copies picked into the
-- hand and dropped into slots (a click on a slot's piece offers the held one to that slot).
puzzles.shelf = function()
    neo.puzzle.make({ id = "shelf", title = "Shelf", enter = watching("pick", "drop", "move"),
        structures = {
            { kind = "slots", id = "shelf", count = 3, capacity = 1, y = 120, accepts = { "red", "c" }, pieces = { { kind = "red", color = "red", label = "r" } } },
            { kind = "tray", y = 300, h = 80, w = 400, x = 100,
              sources = { { id = "well", kind = "c", count = 2, x = 600, y = 310, w = 60, h = 60, piece = { label = "c" } } } },
        },
        takes = { { take = "drag", parts = "piece:*", snap_to = "places" }, { take = "pick", parts = "well", from = "source" },
            { take = "drop", parts = "slot:*" } },
        spots = { done(function(p) return p.where("piece:1") == "slot:3" and #p.contents("slot:2") == 1 end) } })
end

-- A drop that solves the puzzle, let go over the place of the scene that opens the toggle puzzle: the release ends
-- with the drop.
puzzles.finish = function()
    neo.puzzle.make({ id = "finish", title = "Finish",
        enter = function(p)
            p.kit.on.drop = p.kit.on.drop or {}
            table.insert(p.kit.on.drop, function(pp) pp.solve() end)
        end,
        parts = { cell("piece:1", 40, 300, { w = 50, h = 50, takes = { "drag" } }),
            cell("slot:1", 160, 30, { takes = { "drop" } }) } })
end

-- step_to on a graph: a token moved node to node along the links (a node not linked to its own is refused).
puzzles.step = function()
    neo.puzzle.make({ id = "step", title = "Step", enter = watching("move"),
        structures = { { kind = "graph", nodes = { { 150, 150 }, { 300, 150 }, { 450, 150 }, { 450, 300 } },
            links = { { 1, 2 }, { 2, 3 }, { 3, 4 } }, pieces = { { id = "piece:me", kind = "token", color = "gold", at = "node:1" } } } },
        takes = { { take = "step_to", parts = "node:*" } },
        spots = { done(function(p) return p.where("piece:me") == "node:4" end) } })
end

-- step_to on a hex grid: two pieces, one chosen at a time, each moved along a way of free cells at most two long.
puzzles.step_choose = function()
    neo.puzzle.make({ id = "step_choose", title = "Step (choose)",
        structures = { { kind = "grid", shape = "hex", rows = 3, cols = 3, cell_size = 60, x = 100, y = 100,
            pieces = { { id = "piece:a", kind = "a", label = "A", at = "cell:1:1" }, { id = "piece:b", kind = "b", label = "B", at = "cell:1:3" } } } },
        takes = { { take = "step_to", parts = { "cell:*", "piece:*" }, piece = "piece:*", choose = true, reach = "path", steps = 2 } },
        spots = { done(function(p) return p.where("piece:a") == "cell:3:2" and p.where("piece:b") == "cell:1:2" end) } })
end

-- press lengths: a key whose short and long presses are read as Morse letters (a wrong try clears them).
puzzles.morse = function()
    neo.puzzle.make({ id = "morse", title = "Morse",
        parts = { cell("key", 100, 150, { takes = { { take = "press", long_ms = 300, durations = true, gap_ms = 500,
            decode = "morse", clear_on_wrong = true } } }) },
        spots = { done(function(p) return p.value("key", "text") == "SOS" end) } })
end

-- press lengths read through a table of the maker's, with no separator, the last two letters kept.
puzzles.morse_table = function()
    neo.puzzle.make({ id = "morse_table", title = "Code table",
        parts = { cell("key", 100, 150, { takes = { { take = "press", long_ms = 300, durations = true, gap_ms = 500,
            decode = "table", table = { [".."] = "1", ["-"] = "2" }, separator = "", keep = 2 } } }) },
        spots = { done(function(p) return p.value("key", "text") == "21" end) } })
end

local names = { "press", "toggle", "cycle", "rotate", "drag", "drop", "pick", "slide", "connect", "path", "type", "hold",
    "hover", "key", "pan", "aim", "board", "shelf", "finish", "step", "step_choose", "morse", "morse_table",
    "held", "pressed", "zoom" }
local places = {}
for i, name in ipairs(names) do
    local r, c = math.floor((i - 1) / 6), (i - 1) % 6
    places[#places + 1] = { id = name, label = name, rect = { 20 + c * 128, 20 + r * 120, 118, 100 }, shape = "panel",
        on_click = function() puzzles[name]() end }
end

neo.scene("room", {
    description = "A test room: each panel opens a base puzzle for one take.",
    color = "night",
    places = places,
})
