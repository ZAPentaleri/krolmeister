-- Part of the Krolmeister Project (2019-2026).
-- The Northbound Mail, Day 5 (Friday): Kvalhamn. Vestby has the compass; the chart; the cove and its cairn; the
-- opening at 17:00, and the ending with its epilogue and case summary.

local function say(t) neo.say("player", t) end

NB.conversation("d5_maren_news", {
    with = "maren", start = "hi",
    on_end = function()
        neo.journal.add("d5_news", "Day 5. Vestby has the compass, with the Line's letter. Plate screwed back on. He takes it to the museum at four.")
    end,
    nodes = { hi = {
        say = { { "narrator", "A knock at the door." },
                "Margo! Vestby has it. At two bells this morning, with a letter from the Line.",
                "Tove had to give it to him. He put the plate back on. I watched him do it.",
                "He's taking it to the museum himself at four. He says the \"engraving\" is a teenager's hoax.",
                "He says the Line will call the whole thing a packing error. At the opening." },
        set = { f_d5_news = true },
        replies = {
            { "We need more than a photograph.", done = true, say = { "Captain Lidal's on the bridge wing. He said you'd know why." } },
        },
    } },
})

NB.conversation("d5_lidal_chart", {
    with = "lidal", start = "hi",
    on_end = function()
        if not neo.flag.f_chart_solved then NB.chart() end
    end,
    nodes = { hi = {
        say = function()
            if neo.flag.f_d5_lidal_chart then return { "The margin, my dear. Bearings run back from the mark." } end
            neo.flag.f_d5_lidal_chart = true
            return { "There. Kvalhamn approach. The chart's the officer's. He owes me a favor or forty.",
                "The men gave two bearings from their camp. To the spire. To Seal Skerry.",
                "But you're on the chart, not at the camp. Read the margin." }
        end,
    } },
})

NB.conversation("d5_lidal_gangway", {
    with = "lidal", start = "hi",
    on_end = function() neo.go(NB.port().first) end,
    nodes = { hi = {
        say = { "Take my knife. The old tins rust shut.",
                "I'll go to the museum. Someone should be there who'll say it out loud." },
        run = function()
            neo.flag.f_knife = true
            neo.give("item_knife")
        end,
    } },
})

NB.conversation("d5_maren_museum", {
    with = "maren", start = "hi",
    nodes = { hi = { say = function()
        if neo.flag.f_tin_found then return { "You found something? Then why are you standing here? Show them!" } end
        return { "Did you find the cove? Go! There's time. I think there's time." }
    end } },
})

-- ── the afternoon's calls and the deadline ──────────────────────────────────
function NB.museum_minute(m)
    if neo.var.phase ~= "port" then return end
    local f = neo.flag
    if m >= NB.min_of("15:30") and not f.f_call5 and NB.ashore() then
        f.f_call5 = true
        neo.sound("sounds/ring.wav")
        NB.lines({ { "edmund_phone", "Where are you? The museum's filling with good coats. Vestby's here with a box." },
            { "edmund_phone", "The opening's at five. Don't make me give a speech. I'll talk about walruses." } })
    end
    if m >= NB.min_of("16:00") and not f.f_call_maren and NB.ashore() then
        f.f_call_maren = true
        neo.sound("sounds/ring.wav")
        NB.lines({ { "maren_phone", "He's delivered it. The director's putting it in the case. Plate on. Hurry!" } })
    end
    if m >= NB.min_of("16:30") and not f.f_church_bells then
        f.f_church_bells = true
        neo.sound("sounds/bell.wav", { loops = 4 })
        neo.say("narrator", "Church bells in the town: half past four.")
    end
    if m >= NB.min_of("17:00") and not f.f_finale_begun and not NB.relaxed() then
        NB.lose(NB.TEXT.L4)
    end
end

-- Entering the museum with the cairn's record: the finale.
function NB.finale()
    neo.flag.f_finale_begun = true
    neo.var.phase = "finale"
    neo.clock.set(5, "16:58")
    neo.tasks.done("museum")
    neo.talk("d5_finale")
end

local function finale_step(n, claim, right, other)
    local replies = {}
    for _, r in ipairs(right) do
        replies[#replies + 1] = { r[1], when = r.when, say = r.say, run = r.run, go = "s" .. (n + 1) }
    end
    replies[#replies + 1] = { "(other evidence)", quiet = true, say = { { "vestby", other } } }
    return { say = claim, replies = replies }
end

NB.conversation("d5_finale", {
    with = "fenstad", start = "open",
    on_end = function() NB.ending() end,
    nodes = {
        open = {
            say = { { "narrator", "A murmur. A microphone squeals." },
                    "Welcome. Before we begin, the Rask Line has a statement.",
                    { "vestby", "The compass was mislaid in packing and is now safely here. Any story of an \"engraving\" is a hoax." },
                    { "lidal", "It's not a hoax. It's my great-grandfather." },
                    "Captain, please. ...Miss Ashby? You've been waving at me for a minute." },
            go = "s1",
        },
        s1 = finale_step(1, { { "vestby", "A photograph proves nothing. Photographs are easy." } }, {
            { "This was in a cairn at Skarsund. Signed by all eleven men.", when = function() return neo.flag.f_tin_open end,
              say = { "(She reads.) \"N. Aune brought us home. A. Morkedal, leader.\" ...Oh." } },
        }, "Charming. Next?"),
        s2 = finale_step(2, { { "vestby", "Captain Rask found the men by his own seamanship. Everyone knows it." } }, {
            { "The Lysnes log, 18 August 1901: \"Send ship. N. Aune.\" Rask answered: \"Coming.\"",
              when = function() return neo.flag.k_telegram1901 end,
              say = { "He was sent for. By the navigator." }, run = function() neo.flag.f_finale_log = true end },
            { "The painting's flags: \"Help is coming overland.\"", when = function() return neo.flag.k_hoist end,
              say = { "The painting? Our painting? (She laughs, once.) Nobody ever read it." },
              run = function() neo.flag.f_finale_hoist = true end },
        }, "Stories."),
        s3 = finale_step(3, { "If there's an engraving, it's under the plate.",
                { "vestby", "The plate is the Line's property and stays on." } }, {
            { "The compass is on loan to you. You may examine it. Here's what you'll find.",
              when = function() return neo.flag.f_engraving_photo end,
              say = { "Quite right. (to the guests) We'll examine it now. Together.",
                      { "narrator", "Four screws. The plate lifts. The guests lean in. Crooked letters in brass." },
                      "\"He brought us home.\"" },
              run = function() neo.flag.f_finale_done = true end },
        }, "The plate stays on, Doctor."),
        s4 = {},
    },
})

-- ── the ending ──────────────────────────────────────────────────────────────
function NB.ending()
    local f = neo.flag
    local lines = {
        { "narrator", "Ragna Rask telephones within the hour." },
        { "ragna", "Show the plate beside it. It's part of the story too. The true part is better." },
        { "fenstad", "We're renaming the exhibit. \"He Brought Us Home.\"" },
        { "lidal", "(to the press) My grandmother Kari kept the telegraph at Lysnes. She said it often. Now you have." },
        { "eskil", "Captain? Will you still teach me the stars?" },
        { "lidal", "Every clear night. Bring the card." },
        { "edmund", "Chapter nine has a new title. \"The Quiet Man.\" What do you think?" },
        { "player", "I think it's the first true thing anyone's written about him." },
    }
    if f.f_runa_verse then
        lines[#lines + 1] = { "runa_sung", "...not the man of the Gerda, warm in his bed: the quiet man walked, so the old women said." }
    end
    if f.f_maren_secret then
        lines[#lines + 1] = { "maren", "I told the director about Runa's photo. She said, \"Courier, you brought it home.\" I keep my job." }
    end
    if f.f_lunds_crewdeck then
        lines[#lines + 1] = { "narrator", "A week later, a postcard from Kalvoy: \"Signal at last! Saw the news. We were on the crew deck. Don't tell the purser.\"" }
    end
    if f.k_aune_grave then
        lines[#lines + 1] = { "player", "(to camera) This is Margo's Detours, live from Lysnes churchyard. His stone says it best. \"He brought them home.\"" }
    else
        lines[#lines + 1] = { "player", "(to camera) This is Margo's Detours, live from Kvalhamn. The compass is home. And so is the truth." }
    end
    NB.lines(lines)
    neo.journal.add("d5_opening", "The opening: the plate came off in front of everyone. \"He Brought Us Home.\"")
    neo.timer.start("nb_won", 400, nil, { play = true })
end
neo.on("nb_won", function()
    if neo.busy() then return neo.timer.start("nb_won", 400, nil, { play = true }) end
    local f = neo.flag
    local photos, known = 0, 0
    for _, id in ipairs(NB.PHOTO_ORDER) do if f[id] then photos = photos + 1 end end
    for _, id in ipairs(NB.KEY_KNOWLEDGE) do if f[id] then known = known + 1 end end
    local minutes = math.floor(neo.playtime() / 60000)
    neo.win(string.format("The Northbound Mail: the case is closed. Photos: %d of %d. Key findings: %d of %d. " ..
        "Hints: %d. Days: 5. Time played: %d h %02d min.", photos, #NB.PHOTO_ORDER, known, #NB.KEY_KNOWLEDGE,
        neo.hints_used(), math.floor(minutes / 60), minutes % 60))
end)
