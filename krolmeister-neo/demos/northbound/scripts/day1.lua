-- Part of the Krolmeister Project (2019-2026).
-- The Northbound Mail, Day 1 (Monday): Northbound. The handover at Tarnhavn, the old captain, Silvik's knot board,
-- the captain's dinner by the bells, and a brick at midnight.

local function say(t) neo.say("player", t) end

-- ── the gangway at Tarnhavn ─────────────────────────────────────────────────
NB.scene("s_gangway", {
    title = "Gangway, Tarnhavn Quay",
    color = "slate",
    description = "Gray morning light on wet planks. The Aurora rises black and white above the quay, her red funnel " ..
        "steaming. At the top of the gangway a woman in a museum lanyard holds a brown parcel as if it might break; " ..
        "the purser waits with a clipboard.",
    places = {
        { id = "parcel", label = "Parcel", rect = { 500, 360, 180, 108 }, shape = "box", color = "sand",
          when = function() return not neo.flag.f_d1_handover end,
          on_click = function() NB.handover() end },
        NB.person("maren", "Maren Holt", { 340, 252, 140, 342 }, "d1_maren_gangway", nil, "rose"),
        NB.person("tove", "Tove Hammarberg", { 760, 252, 140, 342 }, "d1_tove_gangway", nil, "teal"),
        { id = "board", label = "Board", rect = { 980, 216, 240, 324 }, shape = "exit", pointer = "go",
          on_click = function()
              if not neo.flag.f_d1_handover then
                  return say("I should film the handover first. Edmund will want it for the book.")
              end
              NB.jump(1, "08:00")
              neo.sound("sounds/whistle.wav")
              neo.say("narrator", "Eight bells. The Aurora sails.")
              neo.go("s_lounge", "forward")
          end },
    },
})

function NB.handover()
    neo.flag.f_d1_handover = true
    neo.clock.set(1, "07:45")
    neo.say("narrator", "Gulls. A ship's horn, far off.")
    NB.lines({
        "Rolling. Day one of the northbound run.",
        "This parcel holds the Fulmar compass. A hundred and twenty-five years old.",
        { "maren", "Please don't bump it. Please." },
        { "tove", "Signed, sealed, registered. It goes in the cage, Ms. Holt. Nobody gets in that cage but me." },
        { "maren", "And me. I check it. Every night." },
        { "tove", "Every night. Yes." },
        "Red wax, nice and crisp. And a proper post office knot. Even the string looks official.",
    })
    NB.photo("ph_handover")
    neo.journal.add("d1_boarding", "Day 1. Boarding at Tarnhavn. The Fulmar compass goes north in the mail room's cage.")
    neo.tasks.done("handover")
end

NB.conversation("d1_maren_gangway", {
    with = "maren", start = "hi",
    nodes = { hi = {
        say = { "Sorry. I'm Maren. Kvalhamn Polar Museum. Courier. First time." },
        replies = {
            { "What's so special about the compass?", once = true,
              say = { "It was on the Fulmar. Rask brought the men home, and the family kept it.",
                      "It's the centerpiece. The opening's Friday. Friday!" } },
            { "You seem nervous.", once = true, say = { "I'm carrying the whole exhibit in a shoebox. Yes. Nervous." } },
            { "Bye.", done = true, say = { "Mind the step. Mind everything." } },
        },
    } },
})

NB.conversation("d1_tove_gangway", {
    with = "tove", start = "hi",
    nodes = { hi = {
        say = { "Tove Hammarberg, purser. Ashby? Cabins 214 and 216.",
                "Your grandfather's already aboard. He's in the lounge, telling the barman about walruses." },
        replies = {
            { "I'm filming for my show. Is that all right?", once = true, say = { "Film the sea all you like. Not my mail room." } },
            { "Bye.", done = true },
        },
    } },
})

-- ── the lounge, Day 1 ───────────────────────────────────────────────────────
NB.conversation("d1_edmund_lounge", {
    with = "edmund", start = "hi",
    on_end = function()
        neo.flag.f_d1_met_edmund = true
        neo.tasks.done("edmund1")
    end,
    nodes = { hi = {
        say = function()
            if neo.flag.f_d1_edmund_hi then return { "Back again? Go and find your captain." } end
            neo.flag.f_d1_edmund_hi = true
            return {
                "There you are! Look at that water. Like poured pewter.",
                { "player", "Grandpa, the compass is aboard. In the mail room!" },
                "I know. Chapter nine, if I can get a word with the old captain.",
                "Sverre Lidal. Master of this very ship for twenty-eight years. I sailed with him in '92.",
            }
        end,
        replies = {
            { "Will you introduce me?", once = true, say = { "He's right there. Carving. Go on, he doesn't bite. He whittles." } },
            { "What do you need for the book?", once = true,
              say = { "The knot board in the Silvik Net Loft. It's famous. Would you photograph it?" },
              run = function() neo.tasks.add("knotboard", "Photograph the Net Loft's knot board for Edmund.") end },
            { "Tell me about the Fulmar.", once = true,
              say = { "Eleven men, a lost ship, and Captain Rask sailing out of the fog. Every child here knows it.",
                      "Though I once heard it told differently. Somewhere up the coast. Long ago.",
                      { "player", "Differently how?" },
                      "I've no idea. That's the trouble with long ago." } },
            { "Bye.", done = true, say = { "Off you go, research assistant." } },
        },
    } },
})

NB.conversation("d1_lidal_lounge", {
    with = "lidal", start = "hi",
    on_end = function()
        neo.flag.f_d1_met_lidal = true
        neo.tasks.done("lidal1")
    end,
    nodes = { hi = {
        say = function()
            if neo.flag.f_d1_lidal_hi then return { "Still here? The sea's more interesting than me." } end
            neo.flag.f_d1_lidal_hi = true
            return { "Ashby's granddaughter. You have his eyes. Nosy ones.",
                { "player", "Margo. What are you carving?" },
                "Little things. Hands need work, or they get old." }
        end,
        replies = {
            { "Can I interview you? On camera?", once = true,
              say = { "About the Fulmar, I suppose. Everyone wants the Fulmar.",
                      "Eleven men walked off the ice. They had a compass that stuck. You tapped the glass twice. Like so.",
                      "They sang a walking song to keep awake. And they called the cove \"the Sisters' kitchen.\" For the two peaks.",
                      { "player", "I've never read any of that." },
                      "No. You wouldn't have." },
              run = function()
                  NB.know("k_lidal_details", "Captain Lidal on the Fulmar: the compass needle stuck (tap the glass twice); the men sang a walking song; they called the cove \"the Sisters' kitchen\". None of it in the books.")
              end },
            { "You were master of the Aurora?", once = true, say = { "Twenty-eight years. I know every rivet. Every rivet knows me." } },
            { "And Captain Rask?", once = true, say = { "(a pause) A fine seaman. He built a fine line." } },
            { "Bye.", done = true, say = { "Mind the stairs. They're older than you." } },
        },
    } },
})

NB.conversation("d1_runa_lounge", {
    with = "runa", start = "hi",
    nodes = { hi = {
        say = { "Runa. I sing for the Line. Songs of the coast. Mostly the Fulmar, honestly." },
        replies = {
            { "You sing about the expedition?", once = true, say = { "I collect old songs from the villages. People sing things the books forgot." } },
            { "Did you see the compass parcel?", once = true, say = { "(a quick look away) Everyone's seen the parcel. Maren carries it like a baby." } },
            { "Bye.", done = true },
        },
    } },
})

NB.conversation("d1_lunds", {
    with = "felix", start = "hi",
    nodes = { hi = {
        say = { "Felix. This is Dagny. We're on our honeymoon. Ask her how many photos she's taken.",
                { "dagny", "Four hundred and twelve. It's a beautiful ship!" } },
        replies = {
            { "Where are you headed?", once = true,
              say = { { "dagny", "Kalvoy, Wednesday. A cottage. No phone signal. Bliss." }, "Bliss, she says. No phone signal." } },
            { "Bye.", done = true },
        },
    } },
})

NB.conversation("d1_eskil", {
    with = "eskil", start = "hi",
    nodes = { hi = {
        say = { "Passengers usually stay inside. It's windy." },
        replies = {
            { "What's your job?", once = true, say = { "Ropes, flags, mail sacks, mopping. Mostly mopping." } },
            { "Is there mail going south too?", once = true,
              say = { "The Skua takes the southbound. We've got no southbound mail this trip. Nothing." },
              run = function() NB.know("k_no_mail") end },
            { "Bye.", done = true, say = { "Don't fall in." } },
        },
    } },
})

NB.conversation("d1_tove_office", {
    with = "tove", start = "hi",
    nodes = { hi = {
        say = { "Purser's office. No, you can't film the cage." },
        replies = {
            { "Who has keys to the cage?", once = true, say = { "The cage key lives in my cabinet. My office is locked. Done." } },
            { "Bye.", done = true },
        },
    } },
})

NB.conversation("tove_busy", {
    with = "tove", start = "hi",
    nodes = { hi = { say = { "Manifests, cargo, a passenger who wants a vegetarian herring. Later, love." } } },
})

-- ── Silvik ──────────────────────────────────────────────────────────────────
NB.conversation("p1_newsagent", {
    with = "newsagent", start = "hi",
    nodes = { hi = {
        say = { "Silvik Posten? Sold out. The old captain off your ship took my last three.",
                { "player", "Three copies?" },
                "Said he likes the crossword. Three times, I suppose." },
        set = { f_d1_paper_heard = true },
        run = function() neo.journal.add("d1_paper", "Silvik: the newsagent says the old captain bought her last three Silvik papers.") end,
    } },
})

-- ── the captain's dinner, by the bells ──────────────────────────────────────
local function beat(time, bell)
    return function()
        NB.jump(1, time)
        neo.journal.add("dinner_" .. time, "Dinner, " .. bell .. " (" .. time .. ").")
    end
end
NB.conversation("d1_dinner", {
    with = "edmund", start = "six",
    on_end = function()
        neo.flag.f_dinner_done = true
        neo.tasks.done("dinner")
        NB.jump(1, "22:30")
        neo.var.phase = "night1"
        neo.var.ring = "e1"
        neo.go("s_cabin")
    end,
    nodes = {
        six = {
            run = beat("19:00", "six bells"),
            say = { { "narrator", "Six bells. 19:00. The captain's table: Lidal, Tove, Maren, Runa, the Lunds, Edmund, Margo." },
                    "Did I ever tell you about the walrus at Kalvoy?",
                    { "player", "Several times." },
                    "Then you know it's true." },
            replies = {
                { "Ask Lidal about the ship.", once = true, quiet = true, say = { { "lidal", "She rolls like a cow in a beam sea. I love her." } } },
                { "Ask Maren how she's doing.", once = true, quiet = true,
                  say = { { "maren", "I'll check it at eight bells. Just to be sure. Is that silly?" }, { "tove", "It's not silly. It's tiring." } } },
                { "Listen.", quiet = true, go = "eight" },
            },
        },
        eight = {
            run = beat("20:00", "eight bells"),
            say = { { "narrator", "Eight bells. 20:00." },
                    { "maren", "That's eight bells. Tove?" },
                    { "tove", "(sighs) Come on, then. Back before the fish." },
                    { "narrator", "Maren and Tove leave. Ten minutes later they're back." },
                    { "maren", "Safe. Seals hard as rock." },
                    { "tove", "As I said." } },
            replies = { { "Listen.", quiet = true, go = "one" } },
        },
        one = {
            run = beat("20:30", "one bell"),
            say = { { "narrator", "One bell. 20:30." },
                    { "lidal", "My pills. Old men and their pills. Excuse me." },
                    { "narrator", "Captain Lidal leaves. Runa goes to the piano." },
                    { "runa_sung", "Out of the ice came eleven men, thin as the wind and as gray..." },
                    "...and the walrus took my hat. My good hat!" },
            replies = { { "Listen.", quiet = true, go = "two" } },
        },
        two = {
            run = beat("21:00", "two bells"),
            say = { { "narrator", "Two bells. 21:00." },
                    { "dagny", "One for the album!" },
                    { "narrator", "A camera clicks." },
                    { "felix", "We're going for a walk. A very legal walk." },
                    { "narrator", "The Lunds slip out." } },
            replies = { { "Listen.", quiet = true, go = "three" } },
        },
        three = {
            run = beat("21:30", "three bells"),
            say = { { "narrator", "Three bells. 21:30." },
                    { "lidal", "Did I miss the walrus?" },
                    "You missed the hat.",
                    { "narrator", "Captain Lidal is back. He wipes his hands on his napkin, though he hasn't eaten." } },
            replies = { { "Listen.", quiet = true, go = "four" } },
        },
        four = {
            run = beat("22:00", "four bells"),
            say = { { "narrator", "Four bells. 22:00." }, { "tove", "That's me. Good night, all." } },
        },
    },
})

-- ── the first call, and midnight ────────────────────────────────────────────
NB.conversation("e1", {
    with = "edmund_phone", start = "call",
    on_end = function() neo.var.ring = nil end,
    nodes = { call = {
        say = function()
            local t = { "Margo? It's your elderly relative. Did you hear the bells tonight?",
                { "player", "Every half hour." },
                "One bell half an hour into a watch, then up to eight at its end. Watches start at midnight, four, eight, noon, four, eight.",
                "There's a card on your wall. Read it, and you'll never need a watch again." }
            if neo.flag.f_knotboard_photo then t[#t + 1] = "And thank you for the knot board. Splendid." end
            t[#t + 1] = "Good night, research assistant."
            return t
        end,
        run = function() NB.know("k_bells") end,
    } },
})

NB.conversation("n1_discovery", {
    with = "tove", start = "cry",
    nodes = {
        cry = {
            say = { { "maren", "No. No, no, no!" },
                    { "strand", "Miss! Passengers aren't... oh, go on. Everyone's up anyway." },
                    { "narrator", "The cage stands open. On the table, the parcel, torn open. Inside, wrapped in newspaper: a brick." },
                    { "maren", "The wax was soft. Soft! I felt it, and I knew." },
                    "I opened it in front of her. A brick. In my mail room.",
                    { "lidal", "(at the door, in a dressing gown) What's all this?" },
                    "Go back to bed, Sverre. Please.",
                    { "lidal", "(a long look at the brick) ...Good night." } },
            run = function()
                neo.flag.f_n1_discovery = true
                neo.tasks.done("shout")
                neo.flag.card8 = true
                neo.journal.add("n1", "Midnight, eight bells: the compass parcel holds a brick. Maren felt the wax: soft.")
            end,
            replies = {
                { "Maren, are you all right?", once = true, say = { { "maren", "They'll say it was me. They'll say I lost it." } } },
                { "Who could get into the cage?", once = true, say = { "Me. That's all. Me." } },
                { "Can I photograph it?", done = true,
                  say = { "For the police. Fine. Don't touch." },
                  run = function() neo.push("c_brick") end },
            },
        },
    },
})

NB.scene("c_brick", {
    title = "The brick parcel",
    closeup = true,
    picture = "pictures/c_brick.png",
    places = {
        { id = "seal", label = "Seal", rect = { 600, 198, 180, 126 }, shape = "item", color = "red",
          on_click = function()
              neo.flag.f_brick_seal = true
              say("Smeared. Not crisp like this morning. And the bird looks... wrong. Fewer feathers.")
          end },
        { id = "knot", label = "Knot", rect = { 380, 306, 180, 126 }, shape = "item", color = "sand",
          on_click = function()
              neo.flag.f_brick_knot = true
              say("That's not a post office knot. It's something fancier. Older.")
          end },
        { id = "paper", label = "Paper", rect = { 820, 396, 280, 144 }, shape = "note",
          on_click = function()
              neo.flag.f_brick_paper = true
              say("Silvik Posten. Today's. So this was wrapped after Silvik.")
          end },
        { id = "photo", label = "Photograph", rect = { 500, 612, 280, 72 }, shape = "picture", draw = true,
          on_click = function()
              if neo.flag.ph_brick then return say("Already in the journal.") end
              NB.photo("ph_brick")
              neo.flag.f_brick_photo = true
              NB.lines({ { "tove", "Everyone to bed. I'm radioing head office." } })
              neo.tasks.add("bed1", "Back to bed. Cabin 214.")
          end },
    },
})
