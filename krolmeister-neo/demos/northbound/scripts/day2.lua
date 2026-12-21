-- Part of the Krolmeister Project (2019-2026).
-- The Northbound Mail, Day 2 (Tuesday): The Brick. Breakfast interviews that give the timeline's cards, Tove and the
-- watch log, Maren's checks, Brannfjord's old codes, Mr. Vestby boarding, and music night.

local function card(n)
    return function()
        if not neo.flag["card" .. n] then
            neo.flag["card" .. n] = true
            neo.journal.add("cards", "Statements about last night go on cards in my casebook, to put in order by the bells.")
        end
    end
end
local function cards(a, b) return function() card(a)() card(b)() end end
local function asked_everyone()
    local f = neo.flag
    if f.card3 and f.card4 and f.card5 then neo.tasks.done("dinner2") end
end

-- ── breakfast ───────────────────────────────────────────────────────────────
NB.conversation("d2_edmund_breakfast", {
    with = "edmund", start = "hi", on_end = asked_everyone,
    nodes = { hi = {
        say = { "A brick! It's like one of my old cases. Except I never had any cases." },
        replies = {
            { "Who left the table last night?", once = true,
              say = { "Sverre went for his pills at one bell. I'd just reached the walrus.",
                      "Back at three bells. He'd missed the hat entirely." },
              run = cards(3, 6) },
            { "What did you hear about the Fulmar, up the coast?", once = true,
              say = { "Something about a mountain. An old lady. I'll think of it in the bath." } },
            { "Bye.", done = true },
        },
    } },
})

NB.conversation("d2_lidal_breakfast", {
    with = "lidal", start = "hi",
    nodes = { hi = {
        say = { "Bad business. A museum's pride, swapped for a brick." },
        replies = {
            { "You left dinner at one bell.", once = true, say = { "My pills. My heart is older than the ship." } },
            { "You bought three Silvik papers.", once = true, when = function() return neo.flag.f_d1_paper_heard end,
              say = { "I like the crossword. I'm slow." } },
            { "Where did you hear about the sticking needle?", once = true, when = function() return neo.flag.k_lidal_details end,
              say = { "Old sailors' talk. Everyone on this coast has a Fulmar story." } },
            { "Bye.", done = true, say = { "Eat something. Detectives faint." } },
        },
    } },
})

NB.conversation("d2_runa_breakfast", {
    with = "runa", start = "hi", on_end = asked_everyone,
    nodes = { hi = {
        say = { "I was at the piano from one bell to four bells. Ask anyone." },
        run = card(4),
        replies = {
            { "You seemed nervous about the parcel yesterday.", once = true,
              say = { "(a sigh) Maren let me hold it. In the lounge. For a photo. For my album sleeve.",
                      "She'll lose her job if you tell. I didn't open it, I swear." },
              set = { f_runa_held = true } },
            { "What songs do you collect?", once = true, say = { "Old ones. Some the Line doesn't like. Come to music night." } },
            { "Bye.", done = true },
        },
    } },
})

local function dagny_photos()
    neo.give("item_dinnerphoto")
    NB.photo("ph_lunds_table")
    NB.photo("ph_lunds_stern")
    neo.flag.k_chair_empty = true
end
NB.conversation("d2_lunds_breakfast", {
    with = "felix", start = "hi", on_end = asked_everyone,
    nodes = { hi = {
        say = { "We went for a walk at two bells. A normal, legal walk.", { "dagny", "Felix." } },
        run = card(5),
        replies = {
            { "Where did you walk?", once = true,
              say = { { "dagny", "The stern. The... crew part. It was closed. There was a chain. We stepped over it." },
                      "The light was amazing! Don't tell the purser." },
              set = { f_lunds_crewdeck = true } },
            { "Did you take photos?", once = true, when = function() return neo.flag.f_lunds_crewdeck end,
              say = { { "dagny", "Of course. Here, I'll send you two. The table, and the stern." } },
              run = function()
                  dagny_photos()
                  neo.say("player", "21:02, and the captain's chair is empty. 21:10, and a lit porthole low on the hull. With someone at it.")
              end },
            { "Bye.", done = true },
        },
    } },
})
NB.dagny_photos = dagny_photos

-- ── Tove and Maren ──────────────────────────────────────────────────────────
NB.conversation("d2_tove", {
    with = "tove", start = "hi",
    on_end = function()
        if neo.flag.f_d2_tove_keys and neo.flag.card7 then
            neo.flag.f_d2_tove_done = true
            neo.tasks.done("tove2")
        end
    end,
    nodes = { hi = {
        say = { "Head office is sending someone. I'm to say nothing. So." },
        replies = {
            { "How does the mail work aboard?", once = true,
              say = { "Registered goes in the cage. Ordinary parcels wait on racks for their port. I sort sacks the night before.",
                      "Codes are on the chart in the mail room. I searched every rack for a museum label. Nothing." } },
            { "Who has keys?", once = true,
              say = { "Cage key's in my cabinet. My office is locked. The only other key is the master's.",
                      { "player", "Captain Moe's?" },
                      "(a beat) The current master's. Yes." },
              run = function()
                  neo.flag.f_d2_tove_keys = true
                  NB.know("k_office_lock", "Tove: the cage key is in her cabinet, her office is locked; the only other key is \"the current master's\".")
              end },
            { "When did dinner start and end?", once = true,
              say = { "Six bells to four bells. I sat through it, except eight bells with Maren." }, run = card(1) },
            { "Could anyone go down to the mail deck after dinner?", once = true,
              say = { "Not past Mr. Strand. From four bells he sits on his stool all night. It's in the watch log." },
              run = function()
                  card(7)()
                  NB.know("k_watchlog", "The watch log: Mr. Strand on his stool from four bells. Nobody down after that but Tove and Maren at eight bells (midnight).")
              end },
            { "Bye.", done = true },
        },
    } },
})

NB.conversation("d2_maren", {
    with = "maren", start = "hi",
    on_end = function()
        if neo.flag.card2 then
            neo.flag.f_d2_maren_done = true
            neo.tasks.done("maren2")
        end
    end,
    nodes = { hi = {
        say = { "I didn't sleep. I keep holding the brick in my head." },
        replies = {
            { "Tell me about the eight-bell check.", once = true,
              say = { "Eight bells, before the main course. Seals hard. Perfect. Then at midnight: soft." },
              run = function()
                  card(2)()
                  neo.journal.add("d2_check", "Maren: at eight bells (20:00) the seals were hard. So the swap came after eight bells.")
              end },
            { "The knot on the brick parcel?", once = true, when = function() return neo.flag.f_brick_photo end,
              say = { "That knot isn't ours. We use the post office knot. Always." } },
            { "Runa says you let her hold it.", once = true, when = function() return neo.flag.f_runa_held end,
              say = { "(a small voice) For one photo. One. In the lounge. It was all sealed. Please don't...",
                      { "player", "Your secret's safe. It wasn't swapped then. The seals were hard at eight bells." },
                      "...Thank you." },
              set = { f_maren_secret = true } },
            { "Bye.", done = true },
        },
    } },
})

NB.conversation("d2_eskil", {
    with = "eskil", start = "hi",
    nodes = { hi = {
        say = { "Busy. Ropes. Very busy." },
        replies = {
            { "Where were you at dinner time?", once = true,
              say = { "On deck. On duty. Mopping. I saw nothing. Nothing at all.", { "player", "That's a lot of nothing." } } },
            { "Bye.", done = true, say = { "Tomorrow the Skua passes. If you help with the flags, maybe I'll have time to talk." } },
        },
    } },
})

-- ── Brannfjord ──────────────────────────────────────────────────────────────
NB.conversation("p2_postmistress", {
    with = "postmistress", start = "hi",
    nodes = { hi = {
        say = { "Old codes? Lovely, weren't they. KH for Kvalhamn, and a number for each counter.",
                "They changed them all in 2009. Only the old-timers still write them." },
    } },
})

NB.conversation("d2_vestby_gangway", {
    with = "vestby", start = "hi",
    on_end = function()
        neo.flag.f_vestby_aboard = true
        neo.talk("board")
    end,
    nodes = { hi = {
        say = { { "narrator", "A man in a good gray suit waits at the foot of the gangway with an attache case." },
                "Ah. You'll be the granddaughter with the camera. Konrad Vestby. Antiques." },
        replies = {
            { "Traveling north?", once = true, say = { "Buying. Old families sell old things in the north. Sad, but useful." } },
            { "Bye.", done = true, say = { "Do keep the lens cap on near me. I photograph badly." } },
        },
    } },
})

-- ── music night ─────────────────────────────────────────────────────────────
NB.conversation("d2_music", {
    with = "runa_sung", start = "song",
    on_end = function()
        neo.flag.f_music_done = true
        neo.tasks.done("music")
    end,
    nodes = { song = {
        say = { { "narrator", "Applause. A chord on the piano." },
                "Out of the ice came eleven men, thin as the wind and as gray.",
                "Rask of the Gerda saw them then, and steered them home that day.",
                "Rask of the Gerda, Rask of the sea, nineteen-hundred-and-one,",
                "he brought them home to Kvalhamn quay, under the August sun.",
                { "lidal", "(very quietly) Nineteen-oh-one." },
                { "narrator", "Captain Lidal gets up and leaves before the applause." } },
        run = function()
            NB.know("k_rescue_year", "The ballad: the rescue was in 1901.")
            neo.journal.add("d2_music", "Music night: Runa's ballad of Rask of the Gerda. Captain Lidal left before the applause.")
        end,
    } },
})

NB.conversation("d2_vestby_music", {
    with = "vestby", start = "hi",
    nodes = { hi = {
        say = { "Charming song. Did you film the brick? I collect oddities." },
        replies = {
            { "Why are you really aboard?", once = true, say = { "Buying. I told you." } },
            { "The Rask Line thanked you for \"discreet services\".", once = true, when = function() return neo.flag.k_vestby_rask end,
              say = { "(a smile with no warmth) Old families need discreet friends. Good evening, Miss Ashby." } },
            { "Bye.", done = true },
        },
    } },
})

NB.conversation("d2_runa_after", {
    with = "runa", start = "hi",
    nodes = { hi = {
        say = { "Did you like it? The Line chose that version." },
        replies = {
            { "Are there other versions?", once = true, set = { f_runa_other = true },
              say = { "There's a verse I collected at Lysnes. My contract says I can't sing it aboard." } },
            { "Sing it for me. Quietly.", once = true, when = function() return neo.flag.f_runa_other end,
              say = { { "runa_sung", "Who walked the mountain, who walked alone, with a needle that sticks and the stars for his own?" },
                      { "runa_sung", "Not the man of the Gerda, warm in his bed: the quiet man walked, so the old women said." },
                      { "player", "A needle that sticks. Captain Lidal said that." },
                      "Did he? I thought only the Lysnes grannies knew it." },
              run = function()
                  neo.flag.f_runa_verse = true
                  neo.journal.add("verse", "Runa's cut verse, collected at Lysnes: \"the quiet man walked, so the old women said.\" With a needle that sticks.")
                  neo.flag.doc_verse = true
              end },
            { "Bye.", done = true },
        },
    } },
})

NB.conversation("e2", {
    with = "edmund_phone", start = "call",
    on_end = function()
        neo.var.ring = nil
        NB.start_night(2)
    end,
    nodes = { call = {
        say = { "That singer's good. Though Rask comes off rather too well.",
                "It's coming back to me. 1979. An old woman in a red house. She said...",
                "No. Gone. Like the hat.",
                "Sleep well. And don't go wandering." },
    } },
})
