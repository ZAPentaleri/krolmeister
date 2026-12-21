-- Part of the Krolmeister Project (2019-2026). MIT license.
-- The Sealed Floor: the prologue (Friday 23:40) and Act 1, "Snowbound" (Saturday): conversations and events.

local F = neo.flag
local A = E.act

-- ── prologue: the crash ─────────────────────────────────────────────────────
function E.prologue_crash()
    E.thinks("Can't sleep. The whole mountain's howling.")
    E.sfx("crash", "A crash of metal, far off. A long scream of gears.")
    E.thinks("That came from the cable car station. There's a light down there... swinging... gone.")
    E.thinks("Somebody's out in this. At twenty to midnight.")
    F.pro_crash = true
    E.journal(1)
    neo.var.act = 1
    neo.clock.set(E.SAT, "08:00")
    neo.say("narrator", "Saturday morning. The storm has closed the mountain in.")
end

-- ── Act 1 events ────────────────────────────────────────────────────────────
E.rule("announce", function() return A() == 1 and neo.scene_now() == "lobby" end, function() neo.talk("announce") end)
E.rule("call1", function() return F.a1_announce and neo.scene_now() ~= "lobby" end, function() neo.talk("edmund_1") end)

E.derive(function()
    if not F.a1_t1_done and F.a1_jonas_met and F.ph_poker then
        F.a1_t1_done = true
        neo.tasks.done("t1")
    end
    if not F.a1_t2_done and E.all("a1_anselm_case", "a1_greta_case", "a1_paula_case") then
        F.a1_t2_done = true
        neo.tasks.done("t2")
    end
    if not F.a1_lock_ready and E.all("doc_marks", "doc_up_grat", "doc_will") then F.a1_lock_ready = true end
    if F.a1_lock_ready and F.doc_trailmap then E.journal(8) end
end)

E.rule("snow_slide", function() return F.a1_t1_done and neo.scene_now() == "terrace" end, function()
    E.sfx("slide", "Snow thunders off the roof.")
    E.thinks("Whoa! That came off the roof right where I was standing.")
    E.thinks("Somebody's been up there. The outer stair...")
    F.a1_snow_slide = true
end)

E.rule("evening", function() return A() == 1 and E.all("a1_t1_done", "a1_t2_done", "a1_p1_done") end, function()
    F.a1_evening = true
    neo.clock.set(E.SAT, "19:30")
    neo.say("narrator", "Saturday evening. Dinner is laid in the dining room.")
end)

E.rule("call2", function() return F.a1_scratches end, function() neo.talk("edmund_2") end)

E.rule("midnight", function()
    return neo.scene_now() == "landing3" and F.a1_lock_ready and F.a1_scratches
end, function()
    F.a1_midnight = true
    neo.clock.set(E.SUN, "00:00")
    neo.talk("midnight")
end)

-- On the landing before everything is read, a nudge.
E.rule("landing_early", function()
    return neo.scene_now() == "landing3" and F.a1_scratches and not F.a1_lock_ready
end, function()
    E.thinks("Midnight, Paula said. Before then I want to have read everything about her marks: the will, her notebook.")
end)

-- ── conversations ───────────────────────────────────────────────────────────
E.conversation("announce", {
    with = "paula", start = "news",
    nodes = { news = {
        say = { "Good morning, everyone. I'm afraid I have news.",
            "The cable car's drive gear was badly damaged last night. Jonas is looking at it now.",
            "Nobody can come up or go down until it's repaired. The landline works, and the kitchen is full.",
            "I've rung the valley police. They'll come up on the first car.",
            { "celeste", "Police? For a broken gear?" },
            "For a gear somebody broke." },
        run = function()
            F.a1_announce = true
            neo.clock.set(E.SAT, "09:00")
            E.journal(2)
            neo.tasks.add("t1", "Find out what happened to the cable car.")
            neo.tasks.add("t2", "Learn what happened in 1926.")
            neo.tasks.add("t3", "Compare the old photographs with the hotel today.")
        end,
    } },
})

E.conversation("edmund_1", {
    with = "edmund", start = "call",
    nodes = { call = {
        say = { { "narrator", "[The phone in my pocket buzzes.]" },
            "Margo! Are you snowed in? They say the car's broken.",
            { "player", "Broken on purpose, Paula thinks. Where are you?" },
            "In Grauwies, at the inn, with a radiator and a very large dumpling.",
            "Listen. I climbed the Edelgrat once, in nineteen seventy-one. I was about your age.",
            "On the path, an old lady passed me going up like a goat. She looked at my map and tutted.",
            "She said the map in the inn was wrong in one place. \"My father put a turn where I had water.\"",
            { "player", "An old lady... Grandpa, that could have been the founder." },
            "I've always wondered! Take pictures of everything. And be careful." },
        set = { a1_call1 = true },
        replies = {
            { "What do you know about the 1926 theft?", once = true,
              say = { "Only what everyone knows: the bellboy, the bolted door.",
                  "I never liked that story. Too neat. Neat stories are usually missing a piece." } },
            { "Bye, Grandpa.", done = true, say = { "Call whenever you're stuck. I'm good at stuck." } },
        },
    } },
})

-- Paula: Act 1 at the desk; Act 3 morning onward (in act3.lua).
function E.talk_paula()
    if A() == 3 then
        neo.talk("paula", F.paula3_said and "menu3" or "act3")
    elseif not F.a1_paula_met then
        neo.talk("paula", "first")
    elseif F.a1_scratches and not F.paula_evening_said then
        neo.talk("paula", "evening")
    else
        neo.talk("paula", "menu")
    end
end

E.conversation("paula", {
    with = "paula", start = "first",
    nodes = {
        first = {
            say = { "You must be Edmund's granddaughter. He says you have a show.",
                { "player", "About historic places. I'd love to film the centenary... whatever happens now." },
                "Then you might as well film the old photographs in the case. Edmund says you do \"then and now.\"" },
            set = { a1_paula_met = true },
            go = "menu",
        },
        evening = {
            say = { "Someone's been at that lock. I'm not waiting for noon.",
                "The will says \"on the day.\" The day begins at midnight. We open it then, all of us, together." },
            set = { paula_evening_said = true },
            go = "menu",
        },
        menu = { replies = {
            { "What happened in 1926?", once = true,
              say = { "The Glacier Necklace. The Wexhams' suite, twenty-one. Bolted from inside.",
                  "The bellboy had the only passkey. My great-aunt's father dismissed him the next morning.",
                  "The papers called us \"the hotel where things vanish.\" It nearly finished us." },
              run = function()
                  F.a1_paula_case = true
                  E.journal(4)
              end },
            { "Can I see the notebook in the case?", once = true,
              say = { "Her route book. I'll unlock the case. Gently, please." }, set = { a1_notebook_open = true } },
            { "What's the will say, exactly?", once = true,
              say = { "There's a copy on my desk in the office. Read it; it's short and very her." }, set = { a1_will_live = true } },
            { "What's the old board in the lodge?", once = true,
              say = { "The bell board. Every room rings its own window.",
                  "White card, room bell. There are red arrows too, but they never move. Nobody knows why." },
              set = { a1_bell_lesson = true } },
            { "Who wrecked the car?", once = true, when = function() return F.ph_poker end,
              say = { "A poker with our crest? From one of our rooms, then.",
                  "Every suite has a fireplace set. I'll not go accusing guests on a Saturday." } },
            { "The speaking tubes, do they still work?", once = true,
              say = { "Whistle twice, Greta says. Once wakes the line, twice rings it." }, set = { a1_tube_rule = true } },
            { "Bye for now.", done = true },
        } },
        act3 = {
            say = { "You look as if you didn't sleep.",
                { "player", "Someone was on your top floor at three in the morning. I came in over the roof." },
                "Over the... Margo! In that wind?",
                { "player", "They'd taken your key." },
                "My key was on its hook this morning." },
            run = function()
                if F.a3_key_hook_seen then neo.say("paula", "...On the wrong hook. I'd not noticed.") end
            end,
            set = { paula3_said = true },
            go = "menu3",
        },
        menu3 = { replies = {
            { "I found this up there.", once = true, when = function() return neo.has("pearl_earring") end,
              say = { "A pearl. I've seen pearls like that at dinner.", "I've seen them every night this week." },
              set = { a3_earring_shown = true } },
            { "Is anyone paying you for the floor?", once = true,
              when = function() return F.a3_key_hook_seen or F.a3_earring_shown end,
              say = { "...Yes.", "The hotel is in debt. Ms. Marlow offered a great deal for \"first look at anything found up there.\"",
                  "I told myself she meant furniture.",
                  "The floor stays open by day, and I'll stay close. Do what you need." },
              run = function()
                  F.a3_paula_trust = true
                  E.journal(14)
              end },
            { "I want to re-enact the night of the theft.", once = true,
              when = function() return F.a3_car_fixed and F.a3_paula_trust end,
              say = { "In her suite?", "She's in the library with a book. My passkey's yours for an hour.",
                  "Take salt from the lodge if you need weight; the old dumbwaiters wouldn't move empty." },
              run = function()
                  F.a3_reenact_started = true
                  neo.tasks.add("t8", "Re-enact the storm night of 9 January 1926.")
              end },
            { "Bye for now.", done = true },
        } },
    },
})

-- Greta: Room 15 in the morning; by the lobby fire in the evening and on Sunday.
function E.talk_greta_lobby()
    if A() == 1 then
        if F.a1_dinner_done and not F.a1_scratches then neo.talk("greta", "scratches") else neo.talk("greta", "midnight_soon") end
    elseif A() == 3 then
        if F.a3_reenact_done and not F.a3_key_given then neo.talk("greta", "key") else neo.talk("greta", "sunday") end
    end
end

E.conversation("greta", {
    with = "greta", start = "first",
    nodes = {
        first = {
            say = { "Come in, come in. You're the girl with the camera. I'm Greta. I kept house for Miss Halder.",
                "The last ten years of her life. I was nineteen. She was terrifying and kind." },
            set = { greta_met = true },
            go = "menu",
        },
        menu = { replies = {
            { "What was she like?", once = true,
              say = { "She never sat anywhere but the window seat, evenings. \"My guard post,\" she called it. Nobody else sat there.",
                  "And she never once spoke of the necklace. But she'd go quiet when guests did." },
              set = { a1_greta_case = true } },
            { "The windows up here are frozen.", once = true,
              say = { "Lift, then push, she'd say. Fifty winters taught her." }, set = { a1_window_rule = true } },
            { "Do the speaking tubes still work?", once = true,
              say = { "Whistle twice. Once only wakes the line. Twice rings it.", "She'd scold me for whistling once." },
              set = { a1_tube_rule = true } },
            { "Did she go on the roof?", once = true,
              say = { "Every evening, to read the weather. She painted her marks on the chimneys so we could find her in the dark." } },
            { "What happened to the bellboy?", once = true,
              say = { "Felix. She said his name once, the last winter. Only once." } },
            { "Bye for now.", done = true },
        } },
        scratches = {
            say = { "Margo. Come and look. I went up to say goodnight to her door. Silly old woman.",
                "There are scratches all round the lock. New ones.",
                { "paula", "Show me. ...Right. That settles it. Midnight." } },
            run = function()
                F.a1_scratches = true
                E.journal(7)
                neo.tasks.add("t4", "Work out how to open the sealed door.")
            end,
        },
        midnight_soon = { say = { "Midnight, then. I'll be there. I promised her I'd see it opened." } },
        sunday = { say = { "You've a look on your face like hers when the weather was turning." } },
        key = {
            say = { { "player", "Greta. The window seat. I think I know what she was guarding." },
                "Then you've read everything. She made me promise: \"for whoever opens my door, once they've read everything.\"",
                "Fifty years I've worn it. Here." },
            run = function()
                F.a3_key_given = true
                neo.give("seat_key")
                neo.checkpoint("seat")
            end,
        },
        knock = {
            say = { "Margo? Are you awake? I can't sleep at my age.", "There's a light on the top floor. It's moving." },
            run = function()
                F.a2_night = true
                neo.tasks.add("t6b", "Who is on the top floor?")
            end,
            replies = {
                { "Wake Paula.", once = true, say = { "Her door's locked and she sleeps like a stone. I knocked." } },
                { "I'll go and look.", done = true, say = { "Then put your coat on." } },
            },
        },
    },
})

-- Dr. Vogt: the library on Saturday; the study on Sunday night (act2.lua).
function E.talk_anselm()
    if A() == 2 then
        if F.a2_letter6_missing and not F.a2_letter6_back then neo.talk("anselm", "letter6") else neo.talk("anselm", "reading") end
    else
        neo.talk("anselm", F.anselm_met and "menu" or "first")
    end
end

E.conversation("anselm", {
    with = "anselm", start = "first",
    nodes = {
        first = {
            say = { "Ah. The granddaughter. Your grandfather once called my book \"thorough.\" I took it as praise." },
            set = { anselm_met = true },
            go = "menu",
        },
        menu = { replies = {
            { "What really happened in 1926?", once = true,
              say = { "What the record says. The bellboy, Brandt, had the passkey.",
                  "He'd been in the suite at 22:40 and seen the necklace. The door was bolted. QED.",
                  "My theory, in chapter four: he climbed the laundry chute." },
              run = function()
                  F.a1_anselm_case = true
                  if not F.doc_affair then
                      F.doc_affair = true
                      neo.documents.give("doc_affair")
                  end
              end },
            { "The laundry chute?", once = true, when = function() return F.a1_chute_seen and F.a1_anselm_case end,
              say = { { "player", "I've seen it. It's a hand's width across." }, "...Chapter four may need a footnote." } },
            { "Why are you here?", once = true,
              say = { "To be the first to read her papers. Before the press makes a fairy tale of them." } },
            { "Bye for now.", done = true },
        } },
        reading = { say = { "Hm? I'm reading. Don't breathe on anything." } },
        letter6 = {
            say = { { "player", "Dr. Vogt. Letter six isn't in the bundle." }, "I'm sure I don't..." },
            replies = {
                { "It's in your jacket pocket.", done = true,
                  say = { "(a long pause) I was going to read it properly. In my room.",
                      "It says the boy was with her at the desk. That he begged her to keep quiet, to save her name.",
                      "Twenty-seven years I've been wrong in print. Take it." },
                  run = function()
                      F.a2_letter6_back = true
                      E.journal(11)
                      neo.journal.add("letter6", "Felix's letter 6: " .. E.LETTERS[6])
                  end },
                { "Maybe it was never there.", once = true,
                  say = { "Quite.", { "player", "(He's holding his jacket very still.)" } } },
            },
        },
    },
})

function E.talk_celeste() neo.talk("celeste", F.celeste_met and "menu" or "first") end
E.conversation("celeste", {
    with = "celeste", start = "first",
    nodes = {
        first = {
            say = { "The girl with the camera! Sit. I collect hotel things: keys, bells, menus. Silver, mostly.",
                { "player", "(Pearl earrings, and a signet ring: a star over a wave.)" } },
            set = { celeste_met = true },
            go = "menu",
        },
        menu = { replies = {
            { "What brings you here?", once = true, say = { "The floor, darling. Who could resist fifty years of locked doors?" } },
            { "Which room are you in?", once = true, say = { "Twenty-one. The famous suite. I asked especially." } },
            { "Were you up last night?", once = true, say = { "In this weather? I took a pill and slept like the dead." } },
            { "Someone's been on the outer stair.", once = true, when = function() return F.a1_prints_seen end,
              say = { "Jonas, surely. Those mechanics climb everything." } },
            { "Do you know how the sealed door opens?", once = true, say = { "I was hoping you'd tell me." } },
            { "Bye for now.", done = true },
        } },
    },
})

-- Jonas: Saturday at the station; Sunday the repair (act3.lua continues).
function E.talk_jonas()
    if A() == 3 then
        if F.a3_car_fixed then neo.talk("jonas", "after")
        elseif F.a3_segment_given then neo.talk("jonas", "governor")
        else neo.talk("jonas", "repair") end
    else
        neo.talk("jonas", F.a1_jonas_met and "menu" or "first")
    end
end

E.conversation("jonas", {
    with = "jonas", start = "first",
    nodes = {
        first = {
            say = { "Mind the glass. Somebody's made a proper mess of my wheel.",
                "Six teeth gone on the bull wheel. Something went through the gear at full speed.",
                "That something. (He points.) Still jammed in there." },
            run = function()
                F.a1_jonas_met = true
                if not F.ph_poker then neo.say("player", "(I should photograph that before anyone moves it.)") end
            end,
            go = "menu",
        },
        menu = { replies = {
            { "Where were you last night?", once = true,
              say = { "Staff cottage. Heard it at twenty to midnight, ran up in my socks.", "Nobody here by then. Just the lamp swinging." } },
            { "Can you fix it?", once = true,
              say = { "There's a spare segment on the shelf. Today I clear the teeth. Tomorrow, with luck, and a second pair of hands." } },
            { "That's the hotel's crest on the handle.", once = true, when = function() return F.ph_poker end,
              say = { "A bell over crossed keys. It's off a fireplace set. Every good room has one." } },
            { "Nice keyring.", once = true,
              say = { "That? An old brass button. My grandmother's.", "She said it came from her first father, whom she never knew. Lucky, I hope." } },
            { "Bye for now.", done = true },
        } },
        repair = {
            say = { "Good. Hands. Bring me the bull wheel segment with the blue paint, off the shelf." },
            set = { a3_jonas_asked = true },
        },
        governor = {
            say = { "Each click moves every gear one tooth.",
                "Get all three white marks on top, together, then pull the lever. Wheel's twenty-four teeth, idler twelve, pinion eight." },
        },
        after = { replies = {
            { "Tell me about your grandmother.", once = true,
              say = { "Ida Roth. Clockmaker's daughter in Kesselbrunn. Adopted.",
                  "She always said the mountain was in our blood. So I came up here to work. Daft, maybe." },
              run = function()
                  if F.a2_ida_photos then neo.say("player", "(ROTH, CLOCKS, KESSELBRUNN. The girl in the founder's photographs.)") end
              end },
            { "Bye for now.", done = true },
        } },
    },
})

E.conversation("dinner", {
    with = "paula", start = "toast",
    nodes = { toast = {
        say = { "A toast. A hundred years tomorrow. To Maren Halder.",
            { "all", "To Maren." },
            { "anselm", "And to the truth, which my book has already established." },
            { "celeste", "And to the floor! Paula, what do you think is up there?" },
            "Letters. Dust. Her stubbornness.",
            { "celeste", "No jewelry? A hundred years, and not one forgotten earring?" },
            { "greta", "She wore none. Not ever." },
            { "jonas", "Car's cleared. I'll fit the segment tomorrow if someone holds the lamp." },
            { "player", "(Celeste asked about jewelry three times. Dr. Vogt asked about papers twice.)" } },
        set = { a1_dinner_done = true },
    } },
    on_end = function() neo.say("narrator", "After dinner, Greta settles by the lobby fire.") end,
})

E.conversation("edmund_2", {
    with = "edmund", start = "call",
    nodes = { call = {
        say = { { "narrator", "[The phone buzzes.]" },
            "Midnight! How gothic. Your grandmother would have loved it.",
            "That bell board you described: I stayed in a lake hotel once with one just like it.",
            "White card for the maid. Red arrow for the dumbwaiter: it meant \"look up, the lift's been called.\"",
            { "player", "Paula says the red arrows never move." },
            "Nobody's called a dumbwaiter in fifty years, I expect." },
        set = { a1_call2 = true },
    } },
})

E.conversation("midnight", {
    with = "paula", start = "open",
    nodes = { open = {
        say = { "Midnight. A hundred years. Everyone's here?",
            { "anselm", "Present. With pencil." },
            { "celeste", "Wouldn't miss it." },
            "The will says \"whoever can read the way.\" Margo, you've been reading all day. Go on." },
    } },
    on_end = function() E.door_puzzle() end,
})
