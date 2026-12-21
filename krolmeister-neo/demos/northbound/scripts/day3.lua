-- Part of the Krolmeister Project (2019-2026).
-- The Northbound Mail, Day 3 (Wednesday): Flags and Knots. The Skua's greeting, Eskil's story, the Lunds' goodbye at
-- Kalvoy, the rescue painting, and Edmund's notebook.

local function say(t) neo.say("player", t) end

NB.conversation("d3_eskil_morning", {
    with = "eskil", start = "hi",
    nodes = { hi = {
        say = { "Skua's due at ten. My hand's sore from the hawser. You can read?",
                { "player", "Generally." },
                "Then come. Bridge wing. Don't touch the chart." },
        replies = {
            { "Go.", done = true, run = function()
                neo.flag.f_d3_bridge = true
                NB.jump(3, "10:00")
                neo.go("s_bridgewing")
            end },
        },
    } },
})

NB.conversation("d3_eskil_flags", {
    with = "eskil", start = "hi",
    on_end = function() NB.flags() end,
    nodes = { hi = {
        say = function()
            if neo.flag.f_flags_intro then return { "The Skua's waiting. Read their flags. Answer properly." } end
            neo.flag.f_flags_intro = true
            return { "Here's the card. Old coast pilot code. Twelve flags, twelve words.",
                "Read what they hoist. Answer properly. The officer's watching.",
                { "officer", "I am watching." } }
        end,
    } },
})

local function eskil_done()
    neo.flag.f_eskil_talked = true
    if neo.flag.k_eskil_parcel and neo.flag.k_masterkey then
        neo.journal.add("d3_eskil", "Eskil: at two bells he saw Captain Lidal on the mail deck stairs with a parcel. Lidal kept his old master key.")
    end
end
NB.conversation("d3_eskil_after", {
    with = "eskil", start = "hi", on_end = eskil_done,
    nodes = { hi = {
        say = function()
            if neo.flag.f_eskil_after_hi then return { "Ask, then. Quick, before the officer finds me something to mop." } end
            neo.flag.f_eskil_after_hi = true
            return { "Keep the card. You earned it. ...Okay. Ask." }
        end,
        run = function()
            if not neo.has("item_flagcard") then neo.give("item_flagcard") end
        end,
        replies = {
            { "Where were you really at two bells?", once = true,
              say = { "On the mail deck stairs. I saw the old man. Captain Lidal. With a parcel.",
                      "He said it was a present for his granddaughter. He doesn't lie. He taught me the stars." },
              run = function() NB.know("k_eskil_parcel") end },
            { "Could the captain open the purser's office?", once = true,
              say = { "He kept his master key. Brass, with an anchor tag. He showed me once. Like a medal." },
              run = function() NB.know("k_masterkey") end },
            { "Do you know this knot?", once = true, when = function() return neo.flag.f_brick_photo end,
              say = { "A Packet Hitch. Nobody ties that. Except him. He ties his shoes with it." },
              run = function() NB.learn_knot() end },
            { "What about the antiques man?", once = true,
              say = { "Vestby? Radio room, every odd bell, all night. Five, seven, one, three. Twenty minutes. Like clockwork.",
                      "He's in 235. The door never latches unless you lift it while you turn the key. Nobody's fixed it in years." },
              run = function()
                  NB.know("k_vestby_radio", "Eskil: Mr. Vestby goes to the radio room every odd bell (five, seven, one, three) for twenty minutes. Cabin 235's door doesn't latch unless lifted.")
                  neo.flag.f_eskil_latch = true
              end },
            { "Bye.", done = true, say = { "Don't get him in trouble. Please." } },
        },
    } },
})

-- The knot learned (from the knot board or from Eskil).
function NB.learn_knot()
    neo.flag.f_knot_matched = true
    neo.tasks.done("knot")
    NB.know("k_knot_packet", "The brick parcel's knot is a Packet Hitch: mail sacks, old packet crews. Not a post office knot. Eskil: \"the old man's knot.\"")
    NB.progress()
end

NB.conversation("d3_vestby_morning", {
    with = "vestby", start = "hi",
    nodes = { hi = {
        say = { "You were up late, I hear. Mr. Strand gossips." },
        replies = {
            { "You searched the mail room.", once = true, when = function() return neo.flag.k_vestby_search end,
              say = { "I'm helping the Line. Quietly. You might help too, by being quiet." } },
            { "Bye.", done = true, say = { "Enjoy the scenery. That's what it's for." } },
        },
    } },
})

NB.conversation("d3_lidal_morning", {
    with = "lidal", start = "hi",
    nodes = { hi = {
        say = function()
            if neo.flag.f_flags_done then return { "Did you see the Skua answer you? Two blasts. That's a compliment." } end
            return { "The Skua's due at ten. Eskil could use a reader." }
        end,
        replies = {
            { "Eskil says you carried a parcel at two bells.", once = true, when = function() return neo.flag.k_eskil_parcel end,
              say = { "A present. For my granddaughter. Eskil's a good boy. Leave him be." } },
            { "Bye.", done = true },
        },
    } },
})

NB.conversation("officer", {
    with = "officer", start = "hi",
    nodes = { hi = { say = function()
        if neo.var.act == 5 then return { "Captain Lidal says you're to have the chart. I say don't spill on it." } end
        return { "Passengers on the bridge wing. Whatever next." }
    end } },
})

-- ── Kalvoy ──────────────────────────────────────────────────────────────────
NB.conversation("d3_lunds_goodbye", {
    with = "dagny", start = "hi",
    nodes = { hi = {
        say = { "You came! We're off to our no-signal cottage.", { "felix", "Bliss. Apparently." } },
        replies = {
            { "Where did you walk at two bells?", once = true, when = function() return not neo.flag.f_lunds_crewdeck end,
              say = { "Fine. The crew deck. We stepped over the chain." }, set = { f_lunds_crewdeck = true } },
            { "Can I have your photos from that night?", once = true,
              when = function() return neo.flag.f_lunds_crewdeck and not neo.has("item_dinnerphoto") end,
              say = { "Of course! The table and the stern. There." }, run = function() NB.dagny_photos() end },
            { "Goodbye. Happy honeymoon.", done = true,
              say = { { "felix", "Send us the episode! When we have signal. In a week." } },
              run = function() neo.tasks.done("lunds") end },
        },
    } },
})

-- ── the evening ─────────────────────────────────────────────────────────────
NB.conversation("d3_edmund_evening", {
    with = "edmund", start = "hi",
    nodes = { hi = {
        say = { "Well? Did Kalvoy have waffles?" },
        replies = {
            { "The painting's flags say \"help is coming overland\".", once = true, when = function() return neo.flag.f_painting_decoded end,
              say = { "Overland. Over the mountain.",
                      "That's it. That's what she said. The old woman in the red house. Lysnes, 1979.",
                      "\"My father walked over the mountain. The steamer came because he fetched it.\"",
                      "I've got her name in my notebook. In my cabin. I'll ring you." },
              run = function() neo.tasks.done("tell_edmund") end },
            { "Tell me the walrus story.", once = true, say = { "Gladly. It was a dark and walrusy night..." } },
            { "Bye.", done = true },
        },
    } },
})

local function notebook()
    neo.flag.f_edmund_notebook = true
    neo.tasks.done("tell_edmund")
    NB.know("k_kari_grandson", "Edmund's notebook, Lysnes, June 1979: Kari Aune, retired telegraphist, daughter of Nils Aune, the Fulmar's navigator. She lived with her grandson Sverre, a young mate. Sverre Lidal.")
end
NB.notebook = notebook
local NOTEBOOK_LINES = {
    "Found it! Notebook number four. Lysnes, June 1979.",
    "\"Kari Aune, widow, retired telegraphist. Her father was Nils Aune, navigator of the Fulmar.\"",
    "\"Lives with her grandson, a young mate on the coastal ships. Sverre.\"",
    { "player", "Sverre. Grandpa. Sverre Lidal." },
    "...Good heavens. He was the boy who made the coffee.",
    "I put her story in a footnote. A footnote! And forgot her name.",
}
NB.NOTEBOOK_LINES = NOTEBOOK_LINES
NB.conversation("e3", {
    with = "edmund_phone", start = "call",
    on_end = function()
        neo.var.ring = nil
        NB.start_night(3)
    end,
    nodes = { call = {
        say = function()
            if neo.flag.f_painting_decoded then
                notebook()
                return NOTEBOOK_LINES
            end
            return { "Just saying good night. Did you see the painting at the lighthouse?",
                "Ring me if anything comes of it. I'll be up with my notebooks." }
        end,
    } },
})
