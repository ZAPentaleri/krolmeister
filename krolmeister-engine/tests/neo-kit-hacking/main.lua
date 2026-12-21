-- Part of the Krolmeister Project (2019-2026).
-- A test of the terminal and hacking presets: a terminal with files, a locked file and declared commands (solved,
-- lost by wrong passwords, and moved and restyled with an on-screen keyboard and a level's goal); a memory dump
-- (solved, locked out, and a generated board by level); a trace race (reached, caught, and a firewall, a proxy and
-- a decoy by level); a signal to align (solved, a wrong try, and other controls by level); and one chain: a terminal
-- command opens a memory dump, whose password unlocks a file that starts a trace race.

local files = {
    ["/home/notes.txt"] = "Remember: the vault word is lantern.",
    ["/home/todo.txt"] = { text = "Buy milk.", hidden = true },
    ["/vault/plan.txt"] = { text = "The plan: meet at the pier.", password = "lantern", set = { "plan_read" } },
    ["/tmp/"] = true,
}

local commands = {
    { name = "whoami", help = "who you are", reply = "guest" },
    { name = "ping", aliases = { "p" }, usage = "ping HOST", args = 1, help = "checks a host",
        reply = "No answer from {arg1}.",
        cases = { { arg = "gate", reply = { "gate answers.", "Link up." }, set = { "gate_up" } } } },
    { name = "decrypt", help = "decrypts the plan", when = { flag = "plan_read" }, reply = "Decrypted." },
    { name = "secret", hidden = true, reply = "You found the hidden command.", outcome = { flag = "secret_found" } },
}

local dump_words = { "LANTERN", "PILLARS", "CRYSTAL", "HARBORS", "LOCKETS", "MARBLES", "TUNNELS", "WINDOWS" }

local race_graph = {
    nodes = { { 80, 200 }, { 220, 120 }, { 220, 280 }, { 380, 120 }, { 380, 280 }, { 540, 200 }, { 700, 200 } },
    links = { { 1, 2 }, { 1, 3 }, { 2, 4 }, { 3, 5 }, { 4, 6 }, { 5, 6 }, { 6, 7 } },
}

local places = {
    { "term", function()
        neo.puzzle.terminal({ id = "term", title = "Terminal", banner = { "WELCOME.", "Type help." }, files = files,
            commands = commands, solve_on = { file = "/vault/plan.txt" }, type_cps = 0 })
    end },
    { "term_lose", function()
        neo.puzzle.terminal({ id = "term_lose", title = "Terminal", files = files, solve_on = { file = "/vault/plan.txt" },
            tries = 2, on_lose = { leave = true, flag = "locked_out" }, type_cps = 0 })
    end },
    { "term_moved", function()
        neo.puzzle.terminal({ id = "term_moved", title = "Amber", theme = "amber", effect = "both", cursor = "underline",
            files = files, commands = commands, keyboard = "onscreen", keys = "ABCDEFGHIJKLMNOPQRSTUVWXYZ /.", per_row = 15,
            input_case = "lower", type_cps = 40, solve_on = { command = "ping gate" },
            levels = { hard = { solve_on = { { command = "ping gate" }, { flag = "secret_found" } } } },
            layout = { screen = { x = 100, y = 40, w = 600, h = 220 } } })
    end },
    { "term_warp", function()
        neo.puzzle.terminal({ id = "term_warp", title = "Monitor", x = 20, y = 20, w = 1240, h = 680, effect = "scanlines", text_size = 40,
            warp = { 300, 80, 900, 110, 880, 520, 320, 560 }, commands = commands, solve_on = { command = "whoami" }, type_cps = 0 })
    end },
    { "dump", function()
        neo.puzzle.memory_dump({ id = "dump", title = "Memory", words = dump_words, answer = "LANTERN", tries = 4, seed = 5 })
    end },
    { "dump_lose", function()
        neo.puzzle.memory_dump({ id = "dump_lose", title = "Memory", words = dump_words, answer = "LANTERN", tries = 2,
            seed = 5, brackets = 0, on_lose = { leave = true, flag = "dump_locked" } })
    end },
    { "dump_gen", function()
        neo.puzzle.memory_dump({ id = "dump_gen", title = "Generated", seed = 0, word_length = 5, count = 6, tries = 3,
            brackets = 3, bracket_does = "dud", theme = "amber", columns = 1,
            levels = { hard = { count = 10, tries = 2 } }, layout = { log = { x = 520, y = 80 } } })
    end },
    { "race", function()
        neo.puzzle.trace_race({ id = "race", title = "Trace", graph = race_graph, start = "1", target = "7", trace_from = "1",
            trace_after_ms = 1500, trace_ms = 900 })
    end },
    { "race_lose", function()
        neo.puzzle.trace_race({ id = "race_lose", title = "Trace", graph = race_graph, start = "1", target = "7", trace_from = "1",
            trace_after_ms = 0, trace_ms = 300, on_lose = { leave = true, flag = "traced" } })
    end },
    { "race_moved", function()
        neo.puzzle.trace_race({ id = "race_moved", title = "Trace", graph = race_graph, start = "1", target = "7", trace_from = "1",
            trace_after_ms = 600, trace_ms = 1600, firewalls = { { node = 6, clicks = 2 } }, proxies = { { node = 4, ms = 3000 } },
            decoys = { { node = 3, ms = 2000 } }, data = { { node = 2, outcome = { flag = "keys_copied" } } },
            levels = { hard = { trace_ms = 1000 } }, layout = { ["node:7"] = { x = 680, y = 360, color = "green", label = "EXIT" }, ["piece:me"] = { color = "orange" } } })
    end },
    { "signal", function()
        neo.puzzle.signal_align({ id = "signal", title = "Signal",
            waves = { { shape = "sine", amp = 2, freq = 2, phase = 0, target = { amp = 3, freq = 2, phase = 90 } } },
            controls = { { param = "amp", form = "arrows" }, { param = "phase", form = "dial" } } })
    end },
    { "signal_wrong", function()
        neo.puzzle.signal_align({ id = "signal_wrong", title = "Signal", check = "try",
            waves = { { shape = "square", amp = 2, freq = 1, phase = 0, target = { amp = 2, freq = 3, phase = 0 } } },
            controls = { { param = "freq", form = "slider" } } })
    end },
    { "signal_moved", function()
        neo.puzzle.signal_align({ id = "signal_moved", title = "Two signals", tolerance = 96,
            waves = { { shape = "saw", amp = 1, freq = 1, phase = 0, target = { amp = 3 } },
                { shape = "points", points = { 0, 1, 0, -1 }, amp = 1, freq = 1, phase = 0, target = { freq = 2 } } },
            controls = { { wave = 1, param = "amp", form = "slider" }, { wave = 2, param = "freq", form = "arrows" } },
            levels = { easy = { tolerance = 70 } }, layout = { scope = { x = 60, y = 60, w = 680, h = 180 } } })
    end },
    -- the match measured against a flat line: a low sine wanted, the player's wave flat (height 0); measured by the
    -- range a flat line already scores 65, measured by a flat line it scores 0, and only the height raised solves
    { "signal_flat", function()
        neo.puzzle.signal_align({ id = "signal_flat", title = "Faint signal", tolerance = 90, match_by = "flat",
            waves = { { shape = "sine", amp = 0, freq = 1, target = { amp = 1 } } },
            controls = { { param = "amp", form = "arrows" } } })
    end },
    { "signal_range", function()
        neo.puzzle.signal_align({ id = "signal_range", title = "Faint signal", tolerance = 90,
            waves = { { shape = "sine", amp = 0, freq = 1, target = { amp = 1 } } },
            controls = { { param = "amp", form = "arrows" } } })
    end },
    { "signal_driven", function()
        neo.puzzle.signal_align({ id = "signal_driven", title = "Driven", show_meter = false,
            waves = { { shape = "triangle", amp = 2, freq = 2, phase = 0, from = { part = "gain" }, target = { amp = 2 } } },
            parts = { { id = "gain", x = 760, y = 120, w = 80, h = 40, value = 0, allowed = { 0, 50, 100 }, wrap = false,
                show = "value", takes = { "cycle" } } } })
    end },
    { "chain", function()
        neo.puzzle.open("chain_term")
    end },
}

neo.puzzle.define("terminal", { id = "chain_term", title = "Mainframe", type_cps = 0,
    files = { ["/secure/route.txt"] = { text = "Route open. Starting the trace...", password = "LANTERN",
        open = "chain_race", back = false } },
    commands = { { name = "crack", help = "opens the memory dump", reply = "Dumping memory...", open = "chain_dump" } },
    solve_on = { file = "/secure/route.txt" } })
neo.puzzle.define("memory_dump", { id = "chain_dump", title = "Memory", words = dump_words, answer = "LANTERN",
    tries = 4, seed = 5 })
neo.puzzle.define("trace_race", { id = "chain_race", title = "Trace", graph = race_graph, start = "1", target = "7",
    trace_from = "1", trace_after_ms = 2000, trace_ms = 1000 })

local list = {}
for i, pl in ipairs(places) do
    list[i] = { id = pl[1], label = pl[1], rect = { 20 + ((i - 1) % 5) * 155, 10 + math.floor((i - 1) / 5) * 36, 145, 30 },
        shape = "panel", on_click = pl[2] }
end

neo.scene("room", {
    description = "A test room: each panel opens a terminal or hacking puzzle.",
    color = "night",
    places = list,
})
