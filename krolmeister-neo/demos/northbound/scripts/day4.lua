-- Part of the Krolmeister Project (2019-2026).
-- The Northbound Mail, Day 4 (Thursday): Lysnes. Lidal deflects about Kari Aune; the telegraph station and the
-- churchyard; the Kvalhamn mail sorted; the confession, step by step; and what lies under the plate.

local function say(t) neo.say("player", t) end

NB.conversation("d4_lidal", {
    with = "lidal", start = "hi",
    on_end = function()
        if neo.flag.f_d4_kari_asked then
            neo.flag.f_d4_lidal_kari = true
            neo.tasks.done("kari")
        end
    end,
    nodes = { hi = {
        say = { "You look like your grandfather when he's got hold of something." },
        replies = {
            { "Your grandmother was Kari Aune.", once = true, when = function() return neo.flag.k_kari_grandson end,
              say = { "(a long pause) Some stories belong to families.",
                      "She was a telegraphist. At Lysnes. Go and see the station. Then ask me again." },
              set = { f_d4_kari_asked = true } },
            { "Vestby has orders: the plate must stay on the compass.", once = true, when = function() return neo.flag.k_plate_secret end,
              say = { "Does he. (He sets down his knife.) Then the Rasks remember more than they say." } },
            { "Bye.", done = true },
        },
    } },
})

NB.conversation("d4_tove", {
    with = "tove", start = "hi",
    on_end = function() neo.tasks.add("sorting", "Help Tove sort the Kvalhamn mail.") end,
    nodes = { hi = {
        say = { "Tonight I sort the Kvalhamn mail. Last port. Ten parcels, four sacks.",
                "You like puzzles. Come help at seven. Nobody else volunteers." },
        set = { f_d4_tove_invite = true },
        replies = {
            { "Head office's man is in your mail room at night.", once = true, say = { "I know. I'm told to let him. I don't like it." } },
            { "Bye.", done = true },
        },
    } },
})

NB.conversation("d4_maren", {
    with = "maren", start = "hi",
    nodes = { hi = {
        say = { "Mr. Vestby says when it's found, the Line will say I mislaid it. That it was never stolen.",
                "He says I should be grateful." },
        replies = {
            { "You did nothing wrong.", once = true, say = { "I let Runa hold it. That's not nothing." } },
            { "Bye.", done = true },
        },
    } },
})

NB.conversation("d4_vestby", {
    with = "vestby", start = "hi",
    nodes = { hi = {
        say = { "Someone was in my cabin. Lemon sweet wrappers moved. I count them." },
        replies = {
            { "Someone wants the plate kept on.", once = true, say = { "Someone pays me. That's the whole of my curiosity. I recommend it." } },
            { "Bye.", done = true },
        },
    } },
})

NB.conversation("d4_runa", {
    with = "runa", start = "hi",
    nodes = { hi = { say = function()
        if neo.var.act == 3 then return { "Kalvoy today. The light has the real painting, you know. Not the poster." } end
        return { "Lysnes today. That's where I found the walking verse. Ask for the red house." }
    end } },
})

NB.conversation("d4_edmund_station", {
    with = "edmund", start = "hi",
    nodes = { hi = {
        say = { "Here's where she worked. Kari. Forty years at that key." },
        replies = {
            { "Look at the log. 18 August 1901.", once = true, when = function() return neo.flag.k_telegram1901 end,
              say = { "\"Eleven Fulmar men alive at Sisters Cove, under twin peaks. Send ship. N. Aune.\"",
                      "And the answer, the 19th: \"Coming. Rask.\"",
                      "Rask didn't stumble on them. He was sent for." } },
            { "Bye.", done = true, say = { "Go on. I want to sit with her photograph a while." } },
        },
    } },
})

-- ── the sorting, the query parcel, the confession ───────────────────────────
NB.conversation("d4_sorting", {
    with = "tove", start = "hi",
    nodes = { hi = {
        say = { "Codes on the chart go in their sacks. Anything odd goes on the query shelf.",
                "Ten parcels. The table's yours." },
        set = { f_sorting_intro = true },
    } },
})
NB.conversation("d4_sorting_more", {
    with = "tove", start = "hi",
    nodes = { hi = { say = function()
        if neo.flag["solved.sorting"] and not neo.flag.f_query_found then return { "And the one on the query shelf? Have a look at it." } end
        if neo.flag["solved.sorting"] then return { "Go on. I'm listening." } end
        return { "The parcels are on the table, love. Sacks by the chart." }
    end } },
})

NB.scene("c_query", {
    title = "The query parcel",
    closeup = true,
    back = "s_mailroom",
    color = "sand",
    description = "A plain brown parcel, tied with string. The label, in careful old-fashioned capitals: " ..
        "\"KH-07 / N. AUNE / TO BE CALLED FOR / KVALHAMN\".",
    places = {
        { id = "label", label = "Label", rect = { 440, 252, 400, 126 }, shape = "note",
          on_click = function() NB.query_parcel() end },
        { id = "knot", label = "Knot", rect = { 600, 414, 120, 90 }, shape = "item", color = "sand",
          on_click = function() NB.query_parcel() end },
        { id = "lift", label = "Lift it", rect = { 240, 414, 240, 90 }, shape = "box",
          on_click = function() NB.query_parcel() end },
    },
})

function NB.query_parcel()
    if neo.flag.f_query_found then
        if not neo.talking() then neo.talk("d4_confront") end
        return
    end
    neo.flag.f_query_found = true
    if neo.flag.k_oldcodes then
        say("KH-07. Old code. Kvalhamn, to be called for. Addressed to \"N. Aune\".")
    else
        say("KH-07? Not on the chart. But the label says it plainly: \"N. Aune, to be called for, Kvalhamn.\"")
    end
    NB.lines({
        "Tied with a Packet Hitch. And heavy. Like a box with a compass in it.",
        { "tove", "Nobody called Aune aboard." },
        "No. But I know who'd call for it.",
        { "tove", "(quietly) So do I. I've known since the brick. I hoped I was wrong." },
        { "tove", "Eskil! Ask the captain, the old one, to come down. Please." },
    })
    neo.journal.add("d4_query", "The query parcel: KH-07, \"N. Aune, to be called for, Kvalhamn\". A Packet Hitch. Heavy as a compass in a box.")
    neo.timer.start("nb_confront", 400, nil, { play = true })
end
neo.on("nb_confront", function()
    if neo.busy() then return neo.timer.start("nb_confront", 400, nil, { play = true }) end
    neo.talk("d4_confront")
end)

-- The confrontation: four steps, each passed by the right evidence. Lacking it, Eskil (who fetched the captain) or a
-- pause to think keeps the way open.
local function step(n, claim, right, others)
    local replies = {}
    for _, r in ipairs(right) do
        replies[#replies + 1] = { r[1], when = r.when, say = r.say, run = r.run, go = r.go or ("step" .. (n + 1)) }
    end
    for _, r in ipairs(others or {}) do replies[#replies + 1] = r end
    replies[#replies + 1] = { "(other evidence)", quiet = true, say = { claim[2] } }
    replies[#replies + 1] = { "I need a moment to think.", done = true, say = { "Take your time. I've taken fifty years." } }
    return { say = { claim[1] }, replies = replies }
end

NB.conversation("d4_confront", {
    with = "lidal", start = "start",
    on_end = function()
        if neo.flag.f_lidal_confessed and not neo.flag.f_engraving_photo then neo.go("c_engraving") end
    end,
    nodes = {
        start = {
            say = function()
                if neo.flag.f_confront_begun then return { "Well, my dear? Go on." } end
                neo.flag.f_confront_begun = true
                return { "Tove. Miss Ashby. A parcel party.", { "player", "It's addressed to N. Aune." } }
            end,
            go = "step1",
        },
        step1 = step(1, { "Anyone could post a parcel.", "That proves nothing, my dear." }, {
            { "It's tied with a Packet Hitch. Nobody ties that but you.", when = function() return neo.flag.k_knot_packet end,
              say = { "(He looks at his shoes.) Habit is a terrible witness." } },
        }),
        step2 = step(2, { "I was in my cabin at one bell. My pills.", "I'm an old man. I take pills." }, {
            { "Eskil saw you on the mail deck stairs at two bells, with a parcel.", when = function() return neo.flag.k_eskil_parcel end,
              say = { "The boy. Of course the boy." } },
            { "The Lunds photographed this porthole lit at 21:10. Someone was in here.",
              when = function() return neo.flag.ph_lunds_stern or neo.flag.k_porthole_mailroom end,
              say = { "Honeymooners. Everywhere with their cameras." } },
        }, {
            { "Eskil, you were on deck at two bells. What did you see?", when = function() return not neo.flag.k_eskil_parcel end,
              say = { { "eskil", "(from the door, miserable) The mail deck stairs. You, Captain. With a parcel. I'm sorry." } },
              run = function() NB.know("k_eskil_parcel") end, go = "step3" },
        }),
        step3 = step(3, { "And the cage? Tove's office? I have no key.", "Locks don't open for wishing." }, {
            { "You kept your master key. Brass, with an anchor tag.", when = function() return neo.flag.k_masterkey end,
              say = { "(He takes it from his pocket and sets it on the table.) Twenty-eight years. They never asked for it back." } },
        }, {
            { "Eskil, has the captain still got a key?", when = function() return not neo.flag.k_masterkey end,
              say = { { "eskil", "(a whisper) Brass. With an anchor tag. He showed me once." } },
              run = function() NB.know("k_masterkey") end, go = "step4" },
        }),
        step4 = step(4, { "And why would I? I gave the Line my life.", "Money? Look at my coat. I'm not a thief for money." }, {
            { "Because Kari Aune was your grandmother. And Nils Aune brought them home.", when = function() return neo.flag.k_kari_grandson end,
              say = { "(a long silence)",
                      "She told me when I was nine. Under Rask's plate are our names. And the truth.",
                      "I didn't steal it. I posted it. To the museum's own town. To myself, under his name.",
                      "I meant to walk into the opening and take the plate off in front of everyone.",
                      "Rask's family would have kept it shut forever." },
              run = function()
                  neo.flag.f_lidal_confessed = true
                  neo.journal.add("d4_story", "Captain Lidal's story: Kari Aune's grandson. He didn't steal the compass; he posted it to Kvalhamn, to himself under Nils Aune's name, to take the plate off at the opening.")
              end, go = "open" },
        }),
        open = {
            replies = {
                { "Open it. Show me.", done = true,
                  say = { "It's my parcel. I may open it.",
                          { "narrator", "Inside, in an oilcloth: the brass compass. He taps the glass twice. The needle swings free." },
                          "Four screws. My knife.",
                          { "narrator", "The presentation plate comes away. Under it, scratched by a knife point, tiny and crooked..." } } },
            },
        },
    },
})

NB.scene("c_engraving", {
    title = "Under the plate",
    closeup = true,
    back = false,
    picture = "pictures/c_engraving.png",
    places = {
        { id = "read", label = "Read the scratches", rect = { 120, 108, 600, 450 }, shape = "panel",
          on_click = function()
              NB.lines({ "\"Fulmar men. Camp at Sisters Cove. Spire 60. Seal Skerry 310.\"",
                  "\"N.A. went for help, 14 Aug 1901. He brought us home.\"",
                  "Eleven sets of initials. And a little drawing. A cove under two peaks." })
          end },
        { id = "photo", label = "Photograph it", rect = { 500, 612, 280, 72 }, shape = "picture", draw = true,
          on_click = function()
              if neo.flag.ph_engraving then return end
              NB.photo("ph_engraving")
              neo.flag.f_engraving_photo = true
              neo.tasks.done("sorting")
              NB.lines({
                  { "tove", "It goes in the cage tonight. And I must radio head office. Rules." },
                  { "lidal", "Rules. Yes. (He touches the scratches.) Hello, Gran's father." },
                  "Captain. The bearings. They point to the camp.",
                  { "lidal", "They do. I never knew where it was. Gran didn't either. Nobody wrote it down but them." },
                  { "lidal", "Tomorrow, on the bridge wing. Early." },
              })
              neo.timer.start("nb_day4_night", 400, nil, { play = true })
          end },
    },
})
neo.on("nb_day4_night", function()
    if neo.busy() then return neo.timer.start("nb_day4_night", 400, nil, { play = true }) end
    NB.jump(4, "21:30")
    neo.var.phase = "night4"
    neo.var.ring = "e4"
    neo.go("s_cabin")
end)

NB.conversation("e4", {
    with = "edmund_phone", start = "call",
    on_end = function() neo.var.ring = nil end,
    nodes = { call = {
        say = { "Tove told me. Sverre. Fifty years he carried that.",
                "Mind Vestby. Men like him tidy history. Like a maid with a duster.",
                "Good night, Margo. Proud of you. Don't tell anyone I said so." },
    } },
})
