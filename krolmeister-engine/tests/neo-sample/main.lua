-- Part of the Krolmeister Project (2019-2026).
-- NEO's sample game: three rooms, one item, one conversation, one puzzle. The hall's north side is a picture; the
-- rest are sketch scenes, drawn by the engine from their descriptions and click places.

neo.character("pell", { name = "Mr. Pell", color = "gold", shape = "person" })
neo.character("intercom", { name = "Intercom", color = "teal", filter = "intercom" })

neo.item("key", {
    name = "Brass key",
    picture = "items/key.png",
    icon = "key",
    look = "A small brass key. It looks like it fits an old lock.",
})

neo.scene("hall", {
    title = "Hall",
    facings = {
        {
            id = "north",
            picture = "pictures/hall-north.png",
            places = {
                { id = "study_door", label = "Study door", rect = { 250, 70, 140, 250 }, shape = "door",
                  on_click = function()
                      if neo.flag.study_open then
                          neo.go("study")
                      else
                          neo.say("player", "Locked.")
                      end
                  end,
                  use = {
                      key = function()
                          neo.flag.study_open = true
                          neo.tasks.done("study")
                          neo.say("player", "The key turns.")
                          neo.go("study")
                      end,
                  } },
                { id = "desk", label = "Writing desk", rect = { 440, 220, 170, 110 }, shape = "desk", zoom = "drawer" },
                { id = "pell", label = "Mr. Pell", rect = { 70, 130, 90, 200 }, shape = "person", talk = "pell" },
            },
        },
        {
            id = "south",
            description = "The front of the hall. Old oak doors lead outside; beside them, a brass intercom panel.",
            color = "sand",
            places = {
                { id = "front_door", label = "Front doors", rect = { 220, 80, 200, 240 }, shape = "door",
                  look = function()
                      if neo.flag.heard_code_hint then
                          neo.journal.add("year", "Carved over the front doors: 1947.")
                          return "Carved over the doors: 1947."
                      end
                      return "The way out. Not until I've seen the study."
                  end },
                { id = "intercom", label = "Intercom", rect = { 470, 150, 60, 90 }, shape = "panel",
                  on_click = function()
                      neo.say("intercom", "Front gate. Deliveries go round the back, thank you.")
                  end },
            },
        },
    },
})

neo.scene("drawer", {
    title = "Desk drawer",
    description = "The desk's drawer, pulled open. Pencils, string, and something small and bright.",
    color = "wood",
    places = {
        { id = "key", label = "Brass key", rect = { 280, 200, 80, 50 }, shape = "item", color = "gold", take = "key",
          look = "A small brass key." },
        { id = "pencils", label = "Pencils", rect = { 120, 210, 110, 30 }, shape = "panel", color = "yellow",
          look = "Pencils, all of them blunt." },
    },
})

neo.scene("study", {
    title = "Study",
    description = "A small study. Books to the ceiling, a reading lamp, and an iron safe in the corner.",
    color = "night",
    back = "hall",
    on_enter = function()
        if neo.visited("study") == 1 then
            neo.tasks.add("safe", "Open the safe in the study.")
            neo.timer.start("draft", 3000)
        end
    end,
    places = {
        { id = "books", label = "Bookcase", rect = { 40, 60, 200, 260 }, shape = "bookcase",
          look = "Ledgers, mostly. The house's accounts, back to the year it was built." },
        { id = "lamp", label = "Lamp", rect = { 280, 150, 60, 120 }, shape = "lamp", look = "A green-shaded reading lamp." },
        { id = "safe", label = "Safe", rect = { 420, 170, 150, 150 }, shape = "safe",
          on_click = function()
              neo.flag.saw_safe = true
              neo.puzzle.code({
                  id = "safe",
                  title = "The safe's dial",
                  prompt = "Four figures.",
                  answer = "1947",
                  on_solve = function()
                      neo.tasks.done("safe")
                      neo.journal.add("safe", "The safe opened on 1947.")
                      neo.win("Inside the safe: the deed to the house, and a note that says 'Well done.'")
                  end,
              })
          end },
    },
})

neo.on("draft", function()
    neo.say("player", "A cold draft comes from somewhere.")
end)

neo.conversation("pell", {
    with = "pell",
    start = "hello",
    on_end = function() neo.clock.advance(10) end,
    nodes = {
        hello = {
            say = { "Ah, a visitor. The study is locked, I'm afraid." },
            replies = {
                { "Where might the key be?", once = true, say = { "Try the desk. I never lock the drawer." } },
                { "Do you know the safe's code?",
                  when = function() return neo.flag.saw_safe and not neo.flag.heard_code_hint end,
                  set = { heard_code_hint = true },
                  run = function()
                      neo.journal.add("code", "Mr. Pell: the safe opens on the year the house was built, carved over the front doors.")
                  end,
                  say = { "The year the house was built. It's carved over the front doors." } },
                { "Goodbye.", done = true, say = { "Good day." } },
            },
        },
    },
})

neo.on_start(function()
    neo.tasks.add("study", "Get into the study.")
end)
