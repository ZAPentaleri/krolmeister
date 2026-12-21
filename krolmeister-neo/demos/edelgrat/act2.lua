-- Part of the Krolmeister Project (2019-2026). MIT license.
-- The Sealed Floor: Act 2, "The Founder's Floor" (Sunday 00:00-04:00): reading the floor, the night, the roof
--.

local F = neo.flag
local A = E.act

-- ── reading the floor ───────────────────────────────────────────────────────
E.on_read.doc_register = function() E.journal(10) end
E.on_read.doc_letters = function()
    if F.a2_archive_open and not F.a2_letter6_missing and not F.a2_letter6_back then
        F.a2_letter6_missing = true
        E.thinks("One, two, three, four, five, seven. She numbered them. Letter six is missing.")
        E.thinks("It was here before the cupboard opened. Dr. Vogt's been sitting at this desk all night.")
    end
end
E.on_read.doc_adoption = function() if F.a2_ida_photos then E.journal(12) end end

E.derive(function()
    if A() == 2 and not F.a2_floor_read and F.doc_register and neo.visited("f3_sitting") > 0 and neo.visited("f3_study") > 0
        and neo.visited("f3_bedroom") > 0 and neo.visited("f3_darkroom") > 0 then
        F.a2_floor_read = true
        neo.tasks.done("t5")
    end
end)

-- ── Act 2 events ────────────────────────────────────────────────────────────
E.rule("founder_letter", function() return neo.scene_now() == "f3_hall" and F.a2_door_open end, function()
    neo.talk("founder_letter")
end)

E.rule("close_floor", function()
    return neo.scene_now() == "f3_hall" and E.all("a2_floor_read", "a2_archive_open", "a2_letter6_back")
end, function() neo.talk("a2_close") end)

E.rule("knock", function() return neo.scene_now() == "room14" and F.a2_closed end, function()
    neo.clock.set(E.SUN, "03:00")
    E.sfx("knock", "Three soft knocks.")
    neo.talk("greta", "knock")
end)

E.rule("arrival", function() return neo.scene_now() == "f3_sitting" and F.a2_roof_done end, function()
    F.a2_hatch_found = true
    E.thinks("The cupboard's been dragged away from the wall. There's plaster behind it, a square patch. A hatch, bricked and plastered.")
    E.thinks("And on the rug... a pearl earring.")
    neo.give("pearl_earring")
end)

-- Leaving the floor by its latch after the night: to bed, and Sunday morning.
function E.night_done()
    F.a2_night_done = true
    neo.var.act = 3
    neo.clock.set(E.SUN, "07:00")
    neo.tasks.add("t7", "Help Jonas mend the car.")
    neo.go("room14")
    neo.say("narrator", "Sunday morning. The storm is easing.")
end

-- ── conversations ───────────────────────────────────────────────────────────
E.conversation("founder_letter", {
    with = "paula", start = "read",
    nodes = { read = {
        say = { "There's a letter. It's addressed \"To whoever opens my door.\" (She reads.)",
            "\"I kept what I found, and I kept quiet. Not from shame. From want of anyone who would believe me.\"",
            "\"Everything is here. Read it in order. Begin with the register; end with the seat.\"",
            "\"If my words burn, look at what I saw. M.H., 1975.\"",
            { "celeste", "\"End with the seat\"? What seat?" },
            "Her chair, I suppose. Don't touch anything without asking." },
        run = function()
            F.a2_letter_read = true
            E.journal(9)
            if not F.doc_founder_letter then
                F.doc_founder_letter = true
                neo.documents.give("doc_founder_letter")
            end
        end,
    } },
})

E.conversation("a2_close", {
    with = "paula", start = "close",
    nodes = { close = {
        say = { "Half past one. Out, all of you. I'm locking it and the key goes in my office.",
            { "player", "We've barely started." },
            "She waited fifty years. Her papers can wait till breakfast." },
    } },
    on_end = function()
        F.a2_closed = true
        neo.clock.set(E.SUN, "01:30")
        neo.go("room14")
        E.thinks("Felix had an alibi, and she wrote it down. Why didn't anyone ever read it?")
        neo.say("narrator", "I must have slept.")
    end,
})
