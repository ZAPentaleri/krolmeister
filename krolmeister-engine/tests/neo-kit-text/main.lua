-- Part of the Krolmeister Project (2019-2026).
-- A test of the quiz and text presets: typed fields (judged on Enter, on a Submit part, within the text, by level),
-- a catalog search, an on-screen keyboard; quizzes by choice, with rounds and a pass mark, with every form on pages
-- of two, and one moved by its layout; chats answered by keywords; talks scored by points (in place, and one of the
-- game's conversations), and a deduction board.

neo.conversation("interview", {
    with = "clerk",
    start = "start",
    nodes = {
        start = { say = "You wanted to see me?", replies = {
            { "Where were you last night?", points = 2, go = "night" },
            { "Nice weather today.", points = 0, go = "night" },
        } },
        night = { say = "At the library, until nine.", replies = {
            { "Can anyone confirm that?", points = 2, done = true },
            { "Never mind.", points = 0, done = true },
        } },
    },
})

local catalog = {
    { id = "b1", text = "Moon over Miami", keys = "travel" },
    { id = "b2", text = "The Moonstone", keys = "mystery Collins" },
    { id = "b3", text = "Harbor Lights", keys = "mystery sea" },
}

local q3 = {
    { text = "Two and two?", choices = { "Three", "Four", "Five" }, answer = 2 },
    { text = "The sky on a clear day?", choices = { "Green", "Blue" }, answer = "blue", category = "Nature" },
    { text = "Frozen water?", choices = { "Steam", "Ice", "Fog" }, answer = 2, category = "Nature" },
}

local chat_nodes = {
    { id = "start", say = "hey. who is this?", fallback = "sorry, what?", replies = {
        { keywords = { "nancy", "detective" }, say = "oh, the detective.", go = "ask" },
    } },
    { id = "ask", say = "what do you want to know?", replies = {
        { keywords = "key, cellar", match = "all", say = "the cellar key is under the mat.", go = "done" },
        { keywords = { "key" }, say = "which key?" },
    } },
    { id = "done", say = "good luck." },
}

local talk_nodes = {
    start = { say = { "So, you are asking about the fire." }, replies = {
        { "Tell me what you saw.", points = 1, go = "saw" },
        { "You started it, didn't you?", points = -1, go = "saw" },
    } },
    saw = { say = "Smoke, then the bell.", replies = {
        { "Thank you, that helps.", points = 1, done = true },
        { "That's all?", points = 0, done = true },
    } },
}

local places = {
    { "typed", function()
        neo.puzzle.typed({ id = "typed", title = "Password", prompt = "What lights the coast?",
            answer = { "lighthouse", "light house" }, tries = 3 })
    end },
    { "typed_lose", function()
        neo.puzzle.typed({ id = "typed_lose", title = "Password", answer = "lighthouse", tries = 2,
            on_lose = { leave = true, flag = "locked_out" } })
    end },
    { "typed_moved", function()
        neo.puzzle.typed({ id = "typed_moved", title = "Two fields", submit = "button", submit_label = "Send", match = "within",
            answer = "ada", fields = { { label = "Name" }, { label = "Code", answer = "42", mask = "digits", length = 2 } },
            answers = { { id = "joke", field = "field:1", answer = "nobody", outcome = { flag = "joke_found", say = "Very funny." } } },
            layout = { ["field:2"] = { x = 500, y = 300 }, submit = { x = 40, y = 420 } },
            levels = { hard = { answer = "x" } } })
    end },
    { "search", function()
        neo.puzzle.typed({ id = "search", title = "Catalog", search = catalog, answer = "b2", results = 3 })
    end },
    { "onscreen", function()
        neo.puzzle.typed({ id = "onscreen", title = "Letters", answer = "cab", keyboard = "onscreen", keys = "ABCDE",
            input_case = "lower", per_row = 5 })
    end },
    { "quiz", function()
        neo.puzzle.quiz({ id = "quiz", title = "Quiz", questions = q3 })
    end },
    { "quiz_pass", function()
        neo.puzzle.quiz({ id = "quiz_pass", title = "Quiz", questions = q3, pass = 3, show_score = true,
            levels = { easy = { pass = 2 } } })
    end },
    { "quiz_forms", function()
        neo.puzzle.quiz({ id = "quiz_forms", title = "Forms", per_page = 2, retry = "question", rounds = {
            { title = "Round one", questions = {
                { text = "Pick every even number.", choices = { "1", "2", "3", "4" }, answer = { 2, 4 } },
                { text = "Capital of France?", answer = { "Paris" } },
            } },
            { title = "Round two", questions = {
                { text = "A student wrote: the sun is a star.", given = "Right or wrong?", answer = true },
                { text = "Find the cat.", items = { { label = "Dog" }, { label = "Cat", id = "cat" }, { label = "Owl" } }, answer = "cat" },
            } },
        } })
    end },
    { "quiz_moved", function()
        neo.puzzle.quiz({ id = "quiz_moved", title = "Moved", questions = { q3[1] }, submit = "button", columns = 3,
            layout = { ["choice:1:2"] = { x = 40, y = 300, w = 120 } } })
    end },
    { "chat", function()
        neo.puzzle.chat({ id = "chat", title = "Chat", with = "ada", nodes = chat_nodes, solve_at = "done" })
    end },
    { "chat_lose", function()
        neo.puzzle.chat({ id = "chat_lose", title = "Chat", with = "ada", nodes = chat_nodes, solve_at = "done", misses = 2,
            on_lose = { leave = true, flag = "chat_closed" } })
    end },
    { "chat_moved", function()
        neo.puzzle.chat({ id = "chat_moved", title = "Chat", name = "Stranger", keywords_by = "within", start = "ask", solve_at = "done",
            nodes = chat_nodes, layout = { transcript = { x = 20, y = 60, w = 500, h = 200 }, entry = { x = 20, y = 300, w = 500 } },
            levels = { hard = { solve_at = "nowhere" } } })
    end },
    { "talk", function()
        neo.puzzle.scored_talk({ id = "talk", title = "Witness", with = "clerk", nodes = talk_nodes, pass = 2, show_score = true })
    end },
    { "talk_game", function()
        neo.puzzle.scored_talk({ id = "talk_game", title = "Interview", conversation = "interview", pass = 4,
            on_fail = { flag = "talk_failed", say = "That went badly." }, levels = { easy = { pass = 2 } },
            layout = { ["reply:*"] = { x = 100, w = 600 } } })
    end },
    { "board", function()
        neo.puzzle.scored_talk({ id = "board", title = "Accusation", cards = {
            { id = "cook", label = "The cook" }, { id = "maid", label = "The maid" },
            { id = "knife", label = "A knife" }, { id = "rope", label = "A rope" } },
            accuse = { { "maid", "rope" } }, tries = 3, layout = { ["card:rope"] = { x = 500, y = 300 } } })
    end },
}

local list = {}
for i, pl in ipairs(places) do
    list[i] = { id = pl[1], label = pl[1], rect = { 20 + ((i - 1) % 4) * 190, 10 + math.floor((i - 1) / 4) * 36, 170, 30 },
        shape = "panel", on_click = pl[2] }
end

neo.scene("room", {
    description = "A test room: each panel opens a quiz or text puzzle.",
    color = "night",
    places = list,
})
