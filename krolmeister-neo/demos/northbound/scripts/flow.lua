-- Part of the Krolmeister Project (2019-2026).
-- The Northbound Mail: the shape of each day. A morning aboard (the clock stopped; it jumps when the morning's goals
-- are met), an afternoon in port (the clock running ashore; miss the ship and the game is lost), an evening aboard
-- (a scripted dinner, music night, the mail sorting), and a night (sneaking past the watchman on nights 2 and 3).
-- neo.var.act is the day of the voyage (1-5); neo.var.phase is "morning", "port", "evening", "night" (with the
-- patrol), "night1" or "night4" (without).

NB.TEXT = {
    L1 = "The Aurora's wake fades past the breakwater. Grandpa's on deck, waving something. My bag?",
    L2 = "Mr. Strand walks me to Grandpa's door. That's it for tonight.",
    L4 = "Through the museum windows I see the Line's director on a screen, smiling. \"A packing error,\" she says. " ..
        "The case closes, with the plate on.",
}

NB.TASKS = {
    { { "handover", "Film the handover." }, { "edmund1", "Find Edmund in the lounge." }, { "lidal1", "Meet the old captain." } },
    { { "tove2", "Ask Tove how the mail is kept." }, { "maren2", "Ask Maren about her checks." },
      { "dinner2", "Ask everyone where they were at dinner." }, { "timeline", "Put the evening in order by the bells." } },
    { { "flags", "Help Eskil with the flags." }, { "knot", "Find out who tied the brick parcel's knot." } },
    { { "kari", "Ask Captain Lidal about Kari Aune." } },
    { { "chart", "Find where the engraving points." } },
}

-- ── a new morning ───────────────────────────────────────────────────────────
function NB.morning(act)
    neo.var.act, neo.var.phase, neo.var.catches, neo.var.carry = act, "morning", 0, 0
    neo.clock.set(act, act == 5 and "07:00" or "07:30")
    NB.ring_bells()
    for _, t in ipairs(NB.TASKS[act]) do neo.tasks.add(t[1], t[2]) end
    if act > 1 then neo.go("s_cabin") end
    neo.checkpoint("day" .. act)
end

-- The morning's goals met: the ship comes in to the day's port.
function NB.progress()
    local act, f = neo.var.act, neo.flag
    if neo.var.phase ~= "morning" then return end
    local ready = (act == 1 and f.f_d1_met_edmund and f.f_d1_met_lidal)
        or (act == 2 and f.f_timeline_solved and f.f_d2_tove_done and f.f_d2_maren_done)
        or (act == 3 and f.f_flags_done and f.k_knot_packet)
        or (act == 4 and f.f_d4_tove_invite and f.f_d4_lidal_kari)
        or (act == 5 and f.f_chart_solved)
    if ready then NB.arrive() end
end

function NB.arrive()
    local act, port = neo.var.act, NB.port()
    neo.var.phase = "port"
    NB.jump(nil, port.arrive)
    neo.sound("sounds/whistle.wav")
    if act == 5 then
        neo.say("tove_pa", "Ladies and gentlemen, we are arriving at Kvalhamn, the end of our run. Thank you for sailing with the Rask Line.")
        neo.tasks.add("cove", "Go to the cove.")
        neo.tasks.add("museum", "Be at the museum before 17:00.")
    else
        neo.say("tove_pa", "Ladies and gentlemen, we are arriving at " .. port.name .. ". We sail at " .. port.sail ..
            ". Listen for the whistle.")
        if act == 1 then neo.tasks.add("knotboard", "Photograph the Net Loft's knot board for Edmund.") end
        if act == 2 then neo.tasks.add("postoffice", "Photograph Brannfjord's old post office for Edmund.") end
        if act == 3 then
            neo.tasks.add("painting", "See the painting at Kalvoy.")
            neo.tasks.add("lunds", "Say goodbye to the Lunds (optional).")
        end
        if act == 4 then neo.tasks.add("station", "Visit the Lysnes telegraph station.") end
        neo.tasks.add("aboard" .. act, "Be back aboard before " .. port.sail .. ".")
    end
    -- (Trying again after missing the ship starts from here: the start of the afternoon ashore.)
    neo.checkpoint("port" .. act)
end

-- ── the ship sails: the evening ─────────────────────────────────────────────
function NB.sail()
    local act = neo.var.act
    neo.var.phase = "evening"
    neo.tasks.done("aboard" .. act)
    neo.sound("sounds/whistle.wav")
    neo.say("narrator", "The gangway comes up. The Aurora sails.")
    if act == 1 then
        NB.jump(nil, "18:55")
        neo.go("s_cabin")
        neo.sound("sounds/gong.wav")
        neo.say("tove_pa", "The captain's dinner is served in the saloon.")
        neo.tasks.add("dinner", "Dress for the captain's dinner.")
    elseif act == 2 then
        NB.jump(nil, "20:00")
        neo.tasks.add("music", "Music night.")
        neo.go("s_lounge", "aft")
    elseif act == 3 then
        neo.flag.f_lunds_gone = true
        NB.jump(nil, "19:30")
        neo.tasks.add("tell_edmund", "Tell Edmund about the painting.")
        neo.go("s_lounge", "forward")
    elseif act == 4 then
        NB.jump(nil, "19:00")
        neo.tasks.add("sorting", "Help Tove sort the Kvalhamn mail.")
        neo.go("s_mailroom")
    end
end

-- ── nights ──────────────────────────────────────────────────────────────────
function NB.start_night(act)
    neo.var.phase, neo.var.catches, neo.var.carry = "night", 0, 0
    neo.clock.set(nil, "22:00")
    NB.ring_bells()
    if act == 2 then
        neo.tasks.add("night2", "Follow the footsteps.")
    else
        neo.tasks.add("night3", "Find out what Vestby is really doing.")
    end
    neo.checkpoint("night" .. act)
end

-- The bunk: sleep, if the night's goal is met.
function NB.bunk()
    local act, phase, f = neo.var.act, neo.var.phase, neo.flag
    if phase == "night1" then
        if not f.f_n1_discovery then return NB.midnight() end
        if f.ph_brick then
            neo.tasks.done("bed1")
            return NB.morning(2)
        end
        return neo.say("player", "Not with a brick in the mail room. I want a photo of it first.")
    elseif phase == "night" then
        if act == 2 and f.f_n2_done then return NB.morning(3) end
        if act == 3 and f.f_case_opened then return NB.morning(4) end
        if act == 2 then return neo.say("player", "Those footsteps... I won't sleep till I know.") end
        return neo.say("player", "Vestby's at the radio room every odd bell. I won't sleep till I know what he's doing.")
    elseif phase == "night4" then
        return NB.morning(5)
    end
    neo.say("player", "Not tired. Not yet.")
end

-- Night 1: sleep, eight bells, and a cry from below.
function NB.midnight()
    neo.clock.set(1, "23:58")
    NB.jump(2, "00:00")
    neo.say("narrator", "Eight bells. Midnight. A cry from below.")
    neo.tasks.add("shout", "See what the shouting is about.")
    neo.go("s_mailroom")
end
