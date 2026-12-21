-- Part of the Krolmeister Project (2019-2026).
-- A test of the board and card game presets (board_game, card_game): each rule set won against the opponent at its
-- weakest, lost against it at its strongest, and played again with its options, layout or level changed. A Probe
-- spot (here for the tests only) writes the clicks of the player's next move into the variable `next`: the best
-- move, or the first legal one while the flag `play_first` is set.

local RACE_SIDES = { "player", "rival1", "rival2" }

local function clicks_of(p, m)
    if m.move == "discard" or m.move == "defend" then return "puzzle:" .. m.card
    elseif m.move == "steal" then return "puzzle:cards:" .. RACE_SIDES[m.target]
    elseif m.move == "attack" then return "puzzle:cards:" .. RACE_SIDES[m.target] .. " puzzle:" .. m.card
    elseif m.move == "step" and m.from == m.to then return "puzzle:" .. m.piece .. " puzzle:" .. m.piece
    elseif m.move == "step" or m.move == "jump" then
        local piece = m.from == "start" and "side:player" or m.piece
        return "puzzle:" .. piece .. " " .. (m.to == "off" and "puzzle:side:player" or ("puzzle:" .. m.to))
    elseif m.move == "flood" then return "puzzle:color:" .. m.color
    elseif m.move == "ask" then return "puzzle:" .. m.card
    elseif m.move == "capture_sum" then
        local out = {}
        for _, c in ipairs(m.takes or {}) do out[#out + 1] = "puzzle:" .. c end
        out[#out + 1] = "puzzle:" .. m.card
        return table.concat(out, " ")
    elseif m.move == "draw" then return "puzzle:draw"
    elseif m.move == "pass" or m.move == "stop" then return "puzzle:pass"
    end
    return "unknown:" .. tostring(m.move)
end

local function probe()
    return { id = "probe", x = 700, y = 470, w = 90, h = 36, color = "steel", label = "Probe", act = function(p)
        local t = p.table
        if t.winner() then neo.var.next = "over " .. t.winner() return end
        if t.side() ~= "player" then neo.var.next = "wait" return end
        local st = t.state()
        if st.need_roll then neo.var.next = "puzzle:roll" return end
        local m
        if neo.flag.play_first then m = t.moves()[1] else m = t.best("player", 3) end
        neo.var.next = m and clicks_of(p, m) or "wait"
    end }
end

local function game(kind, def)
    def.spots = def.spots or {}
    def.spots[#def.spots + 1] = probe()
    def.delay_ms = def.delay_ms or 50
    neo.puzzle.define(kind, def)
end

-- ── won at the weakest (the hunts played as the hunters) ─────────────────────
game("board_game", { id = "color", title = "Capture by color", rules = "capture_color", rows = 5, cols = 5,
    strength = 1 })
game("board_game", { id = "ring", title = "Ring race", rules = "ring_race", track_length = 12, pieces = 2,
    strength = 1 })
game("board_game", { id = "fox", title = "Fox and geese", rules = "fox_geese", play_as = "hunter", strength = 1 })
game("board_game", { id = "cows", title = "Monsters and cows", rules = "monsters_cows", play_as = "hunter",
    strength = 1 })
game("board_game", { id = "senet", title = "Senet", rules = "senet", pieces = 2, strength = 1 })
game("board_game", { id = "track", title = "Track race", rules = "track_race", track_length = 12, strength = 1 })
game("card_game", { id = "fish", title = "Go fish", rules = "go_fish", ranks = { "A", "2", "3", "4", "5", "6" },
    hand = 5, strength = 1 })
game("card_game", { id = "scopa", title = "Scopa", rules = "scopa", strength = 1 })
game("card_game", { id = "race", title = "Battle race", rules = "battle_race", strength = 1 })

-- ── lost at the strongest (by the hard level; the hunters need only two) ──────
game("board_game", { id = "color_lose", rules = "capture_color", rows = 5, cols = 5 })
game("board_game", { id = "ring_lose", rules = "ring_race", track_length = 12, pieces = 2 })
game("board_game", { id = "fox_lose", rules = "fox_geese", hunters_win = 2 })
-- (The cows lose when they have not penned the monsters in 40 moves: a draw lost.)
game("board_game", { id = "cows_lose", rules = "monsters_cows", hunters_win = 2, turn_limit = 40, on_draw = "lose" })
game("board_game", { id = "senet_lose", rules = "senet", pieces = 2 })
game("board_game", { id = "track_lose", rules = "track_race", track_length = 12 })
game("card_game", { id = "fish_lose", rules = "go_fish", ranks = { "A", "2", "3", "4", "5", "6" }, hand = 5 })
game("card_game", { id = "scopa_lose", rules = "scopa" })
game("card_game", { id = "race_lose", rules = "battle_race" })

-- ── played with general changes ──────────────────────────────────────────────
-- A board given by letters, four colors, a cell moved by the layout; guided, scored, with a demonstration.
game("board_game", { id = "color_moved", rules = "capture_color", strength = 1, guided = true, scored = true,
    tutorial = { "color:red", "color:green" }, tutorial_ms = 300,
    board = { "RGBY", "GBYR", "BYRG", "YRGB" }, letters = { R = "red", G = "green", B = "blue", Y = "yellow" },
    colors = { "red", "green", "blue", "yellow" }, layout = { ["cell:1:1"] = { x = 60, y = 60 } } })
-- A ring of ten by level, a place moved, two dice of 1 to 3 summed, a throw of 2 again.
game("board_game", { id = "ring_moved", rules = "ring_race", strength = 1, pieces = 1, dice_count = 2,
    dice_faces = { 1, 2, 3 }, again = { 2 }, levels = { easy = { track_length = 10 } },
    layout = { ["track:1"] = { x = 40, y = 40 } } })
-- Played as the fox, which must jump on while it can.
game("board_game", { id = "fox_moved", rules = "fox_geese", strength = 1, play_as = "hunter", chain = "must",
    hunters_win = 4 })
-- Played as the monsters, without corner steps, set elsewhere, needing three cows.
game("board_game", { id = "cows_moved", rules = "monsters_cows", strength = 1, play_as = "hunter", diagonal = false,
    hunters_at = { "cell:1:1", "cell:1:5" }, hunters_win = 3 })
-- Senet with the water at 20 back to 5, no guarded pairs, pieces in a look of their own.
game("board_game", { id = "senet_moved", rules = "senet", strength = 1, pieces = 2, protect = false,
    specials = { [20] = { to = 5 } }, layout = { ["cone:*"] = { color = "gold" } } })
-- A race by 33 cards, a place that carries on, another that carries back.
game("board_game", { id = "track_moved", rules = "track_race", strength = 1, source = "cards", track_length = 10,
    cards = { 1, 2, 3, 1, 2, 3, 1, 2, 3, 1, 2, 3, 1, 2, 3, 1, 2, 3, 1, 2, 3, 1, 2, 3, 1, 2, 3, 1, 2, 3, 1, 2, 3 },
    specials = { [3] = { to = 7 }, [8] = { to = 2 } } })
-- Go fish with three copies of four ranks, books of three, a hand of four.
game("card_game", { id = "fish_moved", rules = "go_fish", strength = 1, ranks = { "A", "K", "Q", "J" }, copies = 3,
    book = 3, hand = 4 })
-- Scopa with six ranks, three suits, two points a sweep, the pile moved.
game("card_game", { id = "scopa_moved", rules = "scopa", strength = 1, ranks = { 1, 2, 3, 4, 5, 6 },
    suits = { "coins", "cups", "swords" }, sweep = 2, layout = { pile = { y = 300 } } })

-- A battle race against one rival on a short track of its own: values renamed, a letter of its own (`d`, two cards
-- drawn; "d2" draws two, then battles on the second value), a hand limit of five, a deck of three kinds.
-- Every act in turn, by a spinner of one: give a card up, take one, draw one, a battle; then the end.
game("card_game", { id = "race_acts", rules = "battle_race", strength = 1, rivals = { "Rival" }, stats = { "red" },
    stat_colors = { "red" }, track = { "s", "-", "t", "+", "1", "e" }, spinner = { 1 }, hand = 3,
    cards = { { label = "Big", count = 6, values = { red = 9, forward = 2, backward = 1 } },
        { label = "Small", count = 6, values = { red = 2, forward = 1, backward = 1 } } } })
game("card_game", { id = "race_moved", rules = "battle_race", strength = 1, rivals = { "Rival" },
    stats = { "red", "blue" }, stat_colors = { "red", "blue" },
    track = { "s", "1", "d2", "t", "-1", "a", "2", "a", "b", "+2", "1", "e" },
    letters = { d = { act = "draw:2", label = "2" } }, max_hand = 5, spinner = { 1, 2, 3 },
    cards = { { label = "Ant", count = 8, values = { red = 3, blue = 9, forward = 3, backward = 2 } },
        { label = "Bee", count = 8, values = { red = 8, blue = 4, forward = 2, backward = 3 } },
        { label = "Moth", count = 8, values = { red = 6, blue = 6, forward = 4, backward = 4 } } },
    layout = { ["track:12"] = { color = "teal" } } })

local ids = { "color", "ring", "fox", "cows", "senet", "track", "fish", "scopa", "race" }
local places = {}
for n, id in ipairs(ids) do
    for k, suffix in ipairs({ "", "_lose", "_moved" }) do
        places[#places + 1] = { id = id .. suffix, label = id .. suffix,
            rect = { 10 + (n - 1) * 88, 20 + (k - 1) * 90, 84, 80 }, shape = "panel",
            on_click = function() neo.puzzle.open(id .. suffix) end }
    end
end

places[#places + 1] = { id = "race_acts", label = "race_acts", rect = { 714, 290, 84, 80 }, shape = "panel",
    on_click = function() neo.puzzle.open("race_acts") end }

neo.scene("room", { description = "A test room: a panel for each table game.", color = "night", places = places })
