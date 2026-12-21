-- Part of the Krolmeister Project (2019-2026). MIT license.
-- The Sealed Floor: Act 3, "The Storm Night" (Sunday): the repair, the re-enactment, the window seat, the smoke and
-- the ending.

local F = neo.flag
local A = E.act

-- ── Act 3 events ────────────────────────────────────────────────────────────
E.rule("call3", function() return A() == 3 end, function() neo.talk("edmund_3") end)
E.rule("call4", function() return F.a3_car_fixed end, function() neo.talk("edmund_4") end)

E.rule("board_reset", function() return neo.scene_now() == "lodge" and F.a3_red_seen end, function()
    neo.say("paula", "(She pulls the lever.) There. Every flag back where it belongs.")
    F.a3_board_reset = true
end)

E.rule("car_arrives", function() return neo.scene_now() == "station" and E.all("a3_plates_read", "a3_necklace_found") end, function()
    F.a3_car_arrives = true
    neo.clock.set(E.SUN, "19:00")
    E.sfx("car", "The cabin bumps into the station.")
    neo.talk("car_arrives")
end)

E.rule("final", function() return neo.scene_now() == "lobby" and F.a3_car_arrives end, function() neo.talk("final_open") end)

-- ── the repair ──────────────────────────────────────────────────────────────
function E.give_segment()
    if not F.a3_jonas_asked then
        E.thinks("He hasn't asked for it yet.")
        return
    end
    neo.take("spare_segment")
    F.a3_segment_given = true
    neo.say("jonas", "That's the one. Hold the lamp... there. Bolted.")
    neo.say("jonas", "Now the governor. Each click moves every gear one tooth.")
    neo.say("jonas", "Get all three white marks on top, together, then pull the lever. Wheel's twenty-four teeth, idler twelve, pinion eight.")
end

function E.car_fixed()
    E.sfx("motor", "The motor hums; cables sing.")
    neo.say("jonas", "Listen to her. She's singing.")
    neo.say("jonas", "I'll send her down empty first. If she's sound, she comes back at seven with the police.")
    neo.say("celeste", "(at the glass) How clever. And so soon.")
    F.a3_car_fixed = true
    F.a3_celeste_library = true
    neo.clock.set(E.SUN, "12:00")
    E.journal(15)
    neo.tasks.done("t7")
    E.check()
end

-- ── the re-enactment's end ──────────────────────────────────────────────────
function E.reenact_done()
    neo.say("player", "Cordelia sent it up. Aurelius took it out and hid it under the window seat. Then they blamed Felix.")
    F.a3_reenact_done = true
    neo.clock.set(E.SUN, "17:00")
    neo.tasks.done("t8")
    neo.tasks.add("t9", "Find what Maren kept.")
    neo.say("narrator", "Five o'clock. Paula has lit the sitting room stove for the evening tour.")
    E.check()
end

-- ── the window seat, and the smoke (puzzle P7) ──────────────────────────────
function E.climax()
    neo.talk("climax")
end

E.conversation("climax", {
    with = "celeste", start = "open",
    nodes = {
        open = {
            say = { { "player", "(Camera on the sill. Recording. This is for the show, and for her.)" },
                { "narrator", "[The little lock turns.]" },
                { "player", "(The lid lifts. A tin box. Inside: a chamois bag, letters, an envelope...)" },
                { "player", "Oh. Oh, it's beautiful." },
                "It is, isn't it. My great-grandmother wore it on her wedding day.",
                { "player", "Ms. Marlow." },
                "Wexham, really. The tin, please." },
            run = function()
                F.a3_seat_opened = true
                neo.take("seat_key")
                neo.tasks.done("t9")
            end,
            replies = {
                { "No.", go = "burn", say = { "I didn't really ask. (She takes it.)" } },
                { "Your family lied about this for a hundred years.", go = "burn",
                  say = { "My family survived. That's all families do. (She takes it.)" } },
            },
        },
        burn = {
            say = { "Letters. \"My man to fetch an item from the linen floor.\" Oh, Aurelius. How careless.",
                { "narrator", "[Paper catches with a soft roar.]" },
                "Paper burns so nicely in these old stoves. I'll close the damper. Keeps the heat in.",
                "And this little thing will simply have been lost again. Goodbye, Margo.",
                { "narrator", "[A key turns.]" } },
        },
    },
    on_end = function()
        neo.sound("sounds/fire.wav")
        F.a3_papers_burned = true
        F.rec_fire = true
        E.journal(20)
        neo.journal.add("rec_fire", "Recording: the sitting room, Sunday evening.", { recording = "sounds/fire.wav",
            alt = "Celeste takes the tin, reads Aurelius's letter, burns the papers in the stove, closes the damper and locks the door." })
        neo.tasks.add("t10", "Catch whoever is doing this.")
        neo.var.sash_lifted = nil
        -- (Ninety seconds of smoke: a countdown not shown, unless the player's options ask for its number; the
        -- smoke thickens and Margo coughs each second of it. With no timers, the smoke waits.)
        if not neo.option("no_timers") then
            neo.countdown.start({ ms = E.SMOKE_MS, on_end = "smoke_out", play = true, show = false })
            neo.timer.start("smoke", 1000, 1000, { play = true })
        end
        neo.sound("sounds/door.wav")
        E.thinks("Smoke. The damper's shut. I need air, then help.")
    end,
})

-- The seconds of smoke so far, read from its countdown (so that nothing in the game's state counts them).
E.SMOKE_MS = 90000
function E.smoke_seconds()
    local left = neo.countdown.left()
    if not left then return 0 end
    return math.floor((E.SMOKE_MS - left) / 1000 + 0.5)
end

-- The smoke thickens each second; when the countdown runs out it is too late.
neo.on("smoke", function()
    local s = E.smoke_seconds()
    if s == 30 or s == 60 then E.sfx("knock", "Margo coughs.") end
end)
neo.on("smoke_out", function()
    E.smoke_stop()
    neo.lose("She got away with it. Paula and Jonas found me by the door an hour later. Celeste went down on the seven o'clock car, and the necklace went with her.")
end)

function E.rescue()
    E.tube("paula", "Lodge. Who's there?")
    neo.say("player", "Paula, the sitting room. She locked me in. She's got the necklace.")
    E.tube("paula", "Jonas! Up the stair, now!")
    E.sfx("door", "The bolt slides.")
    neo.say("jonas", "Stand back from the door! Margo! Are you all right?")
    neo.say("player", "She burned the papers. But the founder said: if my words burn, look at what I saw.")
    F.a3_rescued = true
    E.smoke_stop()
end

-- The smoke over: its timer and countdown stopped.
function E.smoke_stop()
    neo.timer.stop("smoke")
    neo.countdown.stop()
end

-- ── the dumbwaiter's last trip ──────────────────────────────────────────────
function E.dining_hatch()
    neo.say("paula", "(tearing the paper) A hundred years, and the same trick twice.")
    neo.say("player", "The chamois bag. It's here.")
    neo.give("necklace")
    F.a3_necklace_found = true
end

-- ── conversations ───────────────────────────────────────────────────────────
E.conversation("edmund_3", {
    with = "edmund", start = "call",
    nodes = { call = {
        say = { { "narrator", "[The phone buzzes.]" },
            "You went over a roof? In a storm? At three in the morning?",
            { "player", "The founder marked the way." },
            "...Your grandmother would have done exactly the same. Don't tell your mother.",
            "I spent the evening in the village library with their old newspapers. Listen to this.",
            "March 1926: \"Insurer pays Wexham claim in full.\" And 1927: \"Wexham Mills close.\"",
            { "player", "So they got paid. And they were going broke anyway." },
            "People who are going broke don't usually leave their best necklace on a dresser." },
        set = { a3_call3 = true },
    } },
})

E.conversation("edmund_4", {
    with = "edmund", start = "call",
    nodes = { call = {
        say = { { "narrator", "[The phone buzzes.]" },
            "The car runs! Jonas rang the station. Sergeant Moser and I come up at seven.",
            "Keep your camera handy. And stay near people." },
        set = { a3_call4 = true },
    } },
})

E.conversation("car_arrives", {
    with = "edmund_here", start = "arrive",
    nodes = { arrive = {
        say = { { "edmund_here", "Margo! There you are. Sergeant Moser, my granddaughter, who goes over roofs." },
            { "moser", "I'm told you have something to show me." },
            { "player", "Everyone's in the lobby. Including her." } },
    } },
    on_end = function() neo.go("lobby") end,
})
neo.character("edmund_here", { name = "Grandpa Edmund", color = "gold", shape = "person",
    voice = { pitch = 110, speed = 0.9, timbre = "soft", variation = 0.3 } })

E.conversation("final_open", {
    with = "moser", start = "open",
    nodes = { open = {
        say = { { "celeste", "Sergeant, I'm so glad you're here. This girl has been in my suite." },
            "Then let's hear why." },
    } },
    on_end = function() E.final_board() end,
})

E.conversation("ending", {
    with = "paula", start = "end",
    nodes = { ["end"] = {
        say = { { "anselm", "I'll write to every paper. Felix Brandt took nothing. He was at the desk with the woman he loved." },
            { "anselm", "Chapter four will be... a different chapter." },
            "There's a last page to the will. \"My rooms and all I kept, to the line of the child I could not keep.\"",
            "Her papers name her. Ida. Adopted by the Roths, clockmakers, at Kesselbrunn.",
            { "jonas", "...Ida Roth was my grandmother." },
            { "player", "Jonas. Your keyring. This was in her archive." },
            { "jonas", "(holding them together) They're a pair. \"From her first father.\" Felix." },
            { "greta", "She'd have sat you on the window seat. Nobody else ever got to." },
            { "edmund_here", "Do you know, I think that old lady on the path was looking at my map because she wanted to talk to someone." },
            { "edmund_here", "Anyone. About anything but the one thing." },
            { "player", "She talked in the end. She just had to wait a hundred years for someone to listen." },
            { "player", "This has been \"The Guard Post.\" I'm Margo Ashby. Mind the second mark on the map." } },
    } },
    on_end = function()
        F.end_done = true
        E.journal(23)
        neo.tasks.done("t10")
        neo.win("Felix Brandt is cleared after a hundred years, and the founder's floor goes to her line.\n\nThe Sealed Floor: a Margo Ashby mystery. A NEO demo of the Krolmeister Project.")
    end,
})
