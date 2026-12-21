-- Part of the Krolmeister Project (2019-2026).
-- A test of the kit's logic and word presets: each panel opens one sample. Logic boards under rule sets (sudoku,
-- nonogram, minesweeper, number chain, bridges, queens, Shikaku, magnets, counts, light-up, lines of sight,
-- skyscrapers, row and column totals, number link, a pattern), a word search, hangman, an anagram, ciphers (rotors,
-- discs, a table, a cryptogram that keeps its alphabet) and code breaking; each with a wrong or lost form and one
-- changed (parts moved, looks, a level's board).

local SUDOKU = { "1.3.", ".4.2", "2.4.", ".3.1" }
local SUDOKU_SOLUTION = { "1234", "3412", "2143", "4321" }
local HEART = { ".#.#.", "#####", "#####", ".###.", "..#.." }

local function sudoku(id, def)
    def.id, def.title = id, def.title or "Sudoku"
    def.rules = "sudoku"
    def.board = def.board or SUDOKU
    neo.puzzle.logic(def)
end

local places = {
    { "sudoku", function() sudoku("sudoku", {}) end },
    { "sudoku_errors", function()
        sudoku("sudoku_errors", { solution = SUDOKU_SOLUTION, error_limit = 2, lose_outcome = { leave = true, flag = "sudoku_lost" } })
    end },
    { "sudoku_moved", function()
        sudoku("sudoku_moved", { cell_size = 50, x = 120, y = 110, marks = "pencil",
            layout = { ["cell:1:2"] = { x = 40, y = 400 }, ["digit:2"] = { x = 600, y = 420 },
                ["cell:*"] = { looks = { by_given = { [1] = { color = "brick" } } } } },
            levels = { hard = { board = { "1...", "..12", "2.4.", ".3.1" } } } })
    end },
    { "nonogram", function()
        neo.puzzle.logic({ id = "nonogram", title = "Nonogram", rules = "nonogram", solution = HEART, cell_size = 44 })
    end },
    { "nonogram_try", function()
        neo.puzzle.logic({ id = "nonogram_try", title = "Nonogram", rules = "nonogram", check = "try", cell_size = 40, x = 260, y = 140,
            row_clues = { { 1 }, { 3 }, { 1 } }, col_clues = { { 1 }, { 3 }, { 1 } } })
    end },
    { "mines", function()
        neo.puzzle.logic({ id = "mines", title = "Mines", rules = "minesweeper", rows = 4, cols = 4, mines = { "1:4", "4:1" } })
    end },
    { "mines_lose", function()
        neo.puzzle.logic({ id = "mines_lose", title = "Mines", rules = "minesweeper", rows = 4, cols = 4, mines = { "1:4", "4:1" },
            first_safe = false, on_mine = { lose = true, flag = "boom" } })
    end },
    { "mines_ring", function()
        local nodes = {}
        for i = 1, 6 do
            local a = (i - 1) * math.pi / 3
            nodes[i] = { 400 + math.floor(150 * math.cos(a)), 280 + math.floor(150 * math.sin(a)) }
        end
        neo.puzzle.logic({ id = "mines_ring", title = "Mines on a ring", rules = "minesweeper", mines = { "cell:3" },
            structure = { kind = "graph", x = 0, y = 0, nodes = nodes, node_size = 60,
                links = { { 1, 2 }, { 2, 3 }, { 3, 4 }, { 4, 5 }, { 5, 6 }, { 6, 1 } } } })
    end },
    { "mines_random", function()
        neo.puzzle.logic({ id = "mines_random", title = "Mines", rules = "minesweeper", rows = 4, cols = 4, mine_count = 3, seed = 9 })
    end },
    { "chain", function()
        neo.puzzle.logic({ id = "chain", title = "Number chain", rules = "chain", board = { "1..", "..." } })
    end },
    { "bridges", function()
        neo.puzzle.logic({ id = "bridges", title = "Bridges", rules = "bridges", board = { "1.2", "...", "..1" } })
    end },
    { "queens", function()
        neo.puzzle.logic({ id = "queens", title = "Queens", rules = "queens", rows = 4, cols = 4, attack = "queen" })
    end },
    { "shikaku", function()
        neo.puzzle.logic({ id = "shikaku", title = "Rectangles", rules = "shikaku", board = { "2..", ".4." } })
    end },
    { "magnets", function()
        neo.puzzle.logic({ id = "magnets", title = "Magnets", rules = "magnets", dominoes = { "AB", "AB" },
            plus_rows = { 1, 1 }, plus_cols = { 1, 1 } })
    end },
    { "counts", function()
        neo.puzzle.logic({ id = "counts", title = "Counts", rules = "counts", board = { "1.", ".." },
            relations = { { "1:2", "2:1", "match" } } })
    end },
    { "light_up", function()
        neo.puzzle.logic({ id = "light_up", title = "Light up", rules = "light_up", board = { "...", ".2.", "..." } })
    end },
    { "sight", function()
        neo.puzzle.logic({ id = "sight", title = "Cameras", rules = "sight", board = { "C.T" }, place_count = 1 })
    end },
    { "skyscrapers", function()
        neo.puzzle.logic({ id = "skyscrapers", title = "Skyscrapers", rules = "projections", board = { "1.3", "2..", "..2" },
            top = { 3, 2, 1 }, left = { 3, 2, 1 } })
    end },
    { "totals", function()
        neo.puzzle.logic({ id = "totals", title = "Totals", rules = "clues", rows = 2, cols = 2, row_clues = { 1, 2 }, col_clues = { 1, 2 } })
    end },
    { "flow", function()
        neo.puzzle.logic({ id = "flow", title = "Number link", rules = "flow", board = { "A.A", "C.C", "B.B" } })
    end },
    { "pattern", function()
        neo.puzzle.logic({ id = "pattern", title = "Pattern", rules = "patterns", rows = 3, cols = 3, patterns = { { "##" } }, place_count = 2 })
    end },
    { "gen_sudoku", function()
        neo.puzzle.logic({ id = "gen_sudoku", title = "Sudoku (generated)", rules = "sudoku", generate = { seed = 4, size = 4 } })
    end },
    { "gen_mines", function()
        neo.puzzle.logic({ id = "gen_mines", title = "Mines (generated)", rules = "minesweeper", generate = { seed = 2, rows = 5, cols = 5, mines = 3, safe = "3:3", reveal = 1, unique = false } })
    end },
    { "words", function()
        neo.puzzle.word_search({ id = "words", title = "Word search", grid = { "CATS", "OXOX", "DOGX", "XXXX" }, words = { "cat", "dog", "cod" } })
    end },
    { "words_miss", function()
        neo.puzzle.word_search({ id = "words_miss", title = "Word search", grid = { "CATS", "OXOX", "DOGX", "XXXX" }, words = { "cat" },
            wrong_on_miss = true, lose = { tries = 2 }, lose_outcome = { leave = true, flag = "words_lost" } })
    end },
    { "words_rounds", function()
        neo.puzzle.word_search({ id = "words_rounds", title = "Word paths", along = "path", cell_size = 50, x = 100, y = 120,
            layout = { ["word:1"] = { x = 500, y = 400 } },
            rounds = { { grid = { "AB", "CD" }, words = { "BAD" } }, { grid = { "XY", "ZQ" }, words = { "ZYX" } } } })
    end },
    { "hangman", function()
        neo.puzzle.hangman({ id = "hangman", title = "Hangman", words = { "kit" } })
    end },
    { "hangman_lose", function()
        neo.puzzle.hangman({ id = "hangman_lose", title = "Hangman", words = { "kit" }, misses = 2, lose_outcome = { leave = true, flag = "hanged" } })
    end },
    { "hangman_rounds", function()
        neo.puzzle.hangman({ id = "hangman_rounds", title = "Hangman", words = { "ox", "no-go" }, letters = "GNOX",
            layout = { ["letter:O"] = { x = 40, y = 400, color = "gold" } },
            sequences = { { letters = "ON", outcome = { flag = "on_first" } } } })
    end },
    { "anagram", function()
        neo.puzzle.anagram({ id = "anagram", title = "Anagram", words = { "tar", "ace" }, start = { "rat", "eac" } })
    end },
    { "anagram_try", function()
        neo.puzzle.anagram({ id = "anagram_try", title = "Anagram", words = { "tar" }, start = { "rat" }, check = "try" })
    end },
    { "anagram_insert", function()
        neo.puzzle.anagram({ id = "anagram_insert", title = "Anagram", words = { "stone" }, start = { "tones" }, move = "insert",
            accept = { { "notes" } }, layout = { ["tile:1:1"] = { y = 400 } } })
    end },
    { "rotors", function()
        neo.puzzle.cipher({ id = "rotors", title = "Rotors", mode = "rotors", target = "HELLO", key = "BCD", positions = "AAA" })
    end },
    { "discs", function()
        neo.puzzle.cipher({ id = "discs", title = "Discs", mode = "discs", discs = 2, target = "ATTACK", key = "CB",
            layout = { ["disc:2"] = { x = 80, y = 300 } } })
    end },
    { "table", function()
        neo.puzzle.cipher({ id = "table", title = "Cipher table", mode = "table", target = "EQZ",
            table = { from = "ABCDEFGHIJKLMNOPQRSTUVWXYZ", to = "QWERTYUIOPASDFGHJKLZXCVBNM" } })
    end },
    { "cryptogram", function()
        neo.puzzle.cipher({ id = "cryptogram", title = "Cryptogram", mode = "cryptogram", text = "XYZ", target = "CAT", keep = "glyphs",
            legend = true })
    end },
    { "cryptogram_again", function()
        neo.puzzle.cipher({ id = "cryptogram_again", title = "Cryptogram", mode = "cryptogram", text = "ZYX-W", target = "TAC-S", keep = "glyphs" })
    end },
    { "code", function()
        neo.puzzle.code_breaking({ id = "code", title = "Code", colors = { "red", "blue", "green", "yellow" },
            code = { "red", "blue", "green", "yellow" } })
    end },
    { "code_lose", function()
        neo.puzzle.code_breaking({ id = "code_lose", title = "Code", colors = { "red", "blue" }, length = 2, tries = 2, code = { "blue", "red" },
            lose_outcome = { leave = true, flag = "code_lost" } })
    end },
    { "code_short", function()
        neo.puzzle.code_breaking({ id = "code_short", title = "Code", colors = { "red", "blue" }, length = 3, code = { "blue", "blue", "red" },
            layout = { submit = { x = 40, y = 420 }, ["mark:*"] = { looks = { by_mark = { place = { color = "green" } } } } } })
    end },
}

local list = {}
for i, pl in ipairs(places) do
    list[i] = { id = pl[1], label = pl[1], rect = { 10 + ((i - 1) % 5) * 158, 10 + math.floor((i - 1) / 5) * 34, 150, 30 },
        shape = "panel", on_click = pl[2] }
end

neo.scene("room", {
    description = "A test room: each panel opens a logic or word puzzle.",
    color = "night",
    places = list,
})
