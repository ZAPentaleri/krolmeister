-- Part of the Krolmeister Project (2019-2026).
-- The test game of languages and voices: lines given ids by neo.lines and by `id`, a line known by its text, a line
-- made with neo.text, recorded lines (one in its speaker's folder, heard through a filter), a line with cue marks and
-- cue times, a line with no recording (babble), music lowered under a voice, a reply with an id, a sign's picture per
-- language and a language whose typeface lacks some characters. Played by tests/play.txt.

neo.lines({ l_hello = "Hello there.", l_two = "First part.|Second part.", l_quiet = "No recording for this one." })

neo.conversation("chat", {
    with = "guide",
    nodes = {
        start = {
            say = { { "guide", "Ask me anything.", id = "l_ask" } },
            replies = { { "Who are you?", id = "l_who", say = { { "guide", "Your guide." } }, done = true } },
        },
    },
})

neo.scene("hall", {
    title = "The hall", color = "slate", description = "A hall for trying languages.",
    places = {
        { id = "hello", label = "Greeter", rect = { 100, 200, 120, 200 }, shape = "person", on_click = function() neo.say("guide", "Hello there.") end },
        { id = "two", label = "Long speech", rect = { 260, 200, 120, 200 }, shape = "person", on_click = function() neo.say("guide", "First part.|Second part.") end },
        { id = "quiet", label = "Quiet one", rect = { 420, 200, 120, 200 }, shape = "person", on_click = function() neo.say("guide", "No recording for this one.") end },
        { id = "radio", label = "Wireless", rect = { 580, 200, 120, 120 }, shape = "box",
          on_click = function() neo.say("radio", "Calling all stations.", { id = "l_radio" }) end },
        { id = "letters", label = "Letters", rect = { 740, 200, 120, 120 }, shape = "note",
          on_click = function() neo.say("player", neo.text("I have {n} letters.", { n = 3 })) end },
        { id = "music", label = "Gramophone", rect = { 900, 200, 120, 120 }, shape = "box", on_click = function() neo.music("sounds/tune.wav", { volume = 70 }) end },
        { id = "chat", label = "Talker", rect = { 1060, 200, 120, 200 }, shape = "person", talk = "chat" },
        { id = "sign", label = "Sign", rect = { 100, 450, 200, 100 }, picture = "pictures/sign.png", look = "The sign says OPEN." },
    },
})
