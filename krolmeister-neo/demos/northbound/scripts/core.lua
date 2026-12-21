-- Part of the Krolmeister Project (2019-2026).
-- The Northbound Mail: the game's own helpers. The ship's bells on the bar; the pace of the clock (stopped aboard by
-- day, running ashore and at night); photos, knowledge and documents; the day's progress from morning to port to
-- evening to night; and the parts every scene shares.

NB = {}

-- ── settings kept together, easy to change ──────────────────────────────────
-- The difficulty levels (manifest "difficulty"): Deckhand is the gentler one, Navigator the game as designed. A
-- setting given as { deckhand = ..., navigator = ... } is read for the level now (NB.setting).
NB.MS_PER_MINUTE_ASHORE = { deckhand = 3333, navigator = 2500 }   -- 18 or 24 game minutes to a real minute
NB.MS_PER_MINUTE_NIGHT = 5000    -- 12 game minutes to a real minute: a bell every 150 seconds
NB.CREAK_AHEAD = { deckhand = 4, navigator = 2 }   -- minutes of warning before the watchman walks in
NB.WALK_MINUTES = 10             -- between two places of one port
NB.TRAIL_MINUTES = 45            -- the coast path to the cove, each way

NB.DAYS = { "Mon 17 Aug", "Tue 18 Aug", "Wed 19 Aug", "Thu 20 Aug", "Fri 21 Aug", "Sat 22 Aug" }

-- The ports, one a day: arrival, sailing (or, at Kvalhamn, the opening), the first place ashore, the errand
-- photo that must be taken before boarding again.
NB.PORTS = {
    { id = "silvik", name = "Silvik", arrive = "13:00", sail = "15:30", first = "p1_square", errand = "ph_knotboard",
      errand_text = "I promised Edmund the knot board. The Net Loft's just behind the sheds." },
    { id = "brannfjord", name = "Brannfjord", arrive = "13:30", sail = "15:30", first = "p2_lane", errand = "ph_postoffice",
      errand_text = "Edmund's post office photo first. It's just up the lane." },
    { id = "kalvoy", name = "Kalvoy", arrive = "12:30", sail = "15:00", first = "p3_quay", errand = "ph_painting",
      errand_text = "I promised Edmund the painting. It's five minutes up the hill." },
    { id = "lysnes", name = "Lysnes", arrive = "13:00", sail = "15:30", first = "p4_station" },
    { id = "kvalhamn", name = "Kvalhamn", arrive = "12:00", sail = "17:00", first = "p5_quay" },
}
function NB.port() return NB.PORTS[neo.var.act or 1] end

-- A setting for the difficulty level now.
function NB.setting(v) return neo.by_difficulty(v) end
-- The player's option of no timers ("Relaxed: the ship waits for me").
function NB.relaxed() return neo.option("no_timers") == true end

NB.ASHORE = {
    p1_square = true, p1_netloft = true, c_knotboard = true, p2_lane = true, p2_postoffice = true,
    p3_quay = true, p3_lighthouse = true, c_painting = true, p4_station = true, p4_church = true,
    p5_quay = true, p5_cove = true,
}
function NB.ashore() return NB.ASHORE[neo.scene_now()] == true end

-- ── the ship's bells ────────────────────────────────────────────────────────
NB.BELL_WORDS = { "One bell", "Two bells", "Three bells", "Four bells", "Five bells", "Six bells", "Seven bells", "Eight bells" }
function NB.minute()
    local _, m = neo.clock.now()
    return m
end
-- The bells last struck at a minute of the day: one bell half an hour into a watch, up to eight at its end.
function NB.bells(minute)
    local n = math.floor((minute or NB.minute()) % 1440 / 30) % 8
    if n == 0 then n = 8 end
    return n
end
function NB.bell_text(minute) return NB.BELL_WORDS[NB.bells(minute)] end
function NB.ring_bells(n)
    neo.sound("sounds/bell.wav", { loops = n or NB.bells() })
end

-- The bar shows the day, the bells and the time beside them.
neo.clock.text = function()
    local day, minute = neo.clock.now()
    return (NB.DAYS[day] or ("Day " .. day)) .. ", " .. NB.bell_text(minute) .. ", " .. neo.clock.time()
end

-- ── moving the clock ────────────────────────────────────────────────────────
-- A jump (aboard, between goals): the clock set and the bells rung for the hour arrived at.
function NB.jump(day, time)
    neo.clock.set(day or neo.clock.day(), time)
    NB.ring_bells()
end

-- The clock one minute on, as time passes ashore or at night; false when it is held (Relaxed: the ship waits).
function NB.advance_minute()
    if neo.var.phase == "port" and NB.relaxed() then
        local hold = NB.min_of(NB.port().sail) - 10
        if NB.minute() >= hold then
            if not neo.flag["held_" .. neo.var.act] then
                neo.flag["held_" .. neo.var.act] = true
                if neo.var.act == 5 then
                    neo.say("player", "Plenty of time. The opening can't start without the compass, and the compass can't start without me.")
                else
                    neo.say("tove_pa", "Miss Ashby, the Aurora is waiting for you. Take your time. Within reason.")
                end
            end
            return false
        end
    end
    neo.clock.advance(1)
    local m = NB.minute()
    if m % 30 == 0 then
        NB.ring_bells()
        if neo.var.phase == "night" then neo.say("narrator", NB.bell_text(m) .. ".") end
    end
    if neo.var.phase == "night" and NB.night_minute then NB.night_minute(m) end
    if neo.var.phase == "port" then NB.port_minute(m) end
    return true
end

function NB.min_of(t)
    local h, mm = tostring(t):match("^(%d+):(%d+)")
    return tonumber(h) * 60 + tonumber(mm)
end

-- Walking ashore: minutes pass on the way.
function NB.walk(scene, minutes)
    for _ = 1, minutes or NB.WALK_MINUTES do
        if not NB.advance_minute() then break end
        if neo.var.lost then return end
    end
    if not neo.var.lost then neo.go(scene) end
end

-- Waiting where it is safe: the clock runs on until something is heard (or a while has passed).
function NB.wait(most)
    for _ = 1, most or 15 do
        if not NB.advance_minute() then break end
        if neo.busy() or neo.var.lost then break end
    end
end

-- The game's own clock pace: a timer every half second moves the clock ashore and at night (it stops in
-- conversations, puzzles and menus).
function NB.pace()
    if neo.var.phase == "port" and NB.ashore() then return NB.setting(NB.MS_PER_MINUTE_ASHORE) end
    if neo.var.phase == "night" then return NB.setting(NB.MS_PER_MINUTE_NIGHT) end
    return nil
end
neo.on("nb_tick", function()
    if neo.puzzle.open_now() or neo.var.lost then return end
    local per = NB.pace()
    if not per then
        neo.var.carry = 0
    else
        neo.var.carry = (neo.var.carry or 0) + 500
        while neo.var.carry >= per do
            neo.var.carry = neo.var.carry - per
            if not NB.advance_minute() then
                neo.var.carry = 0
                break
            end
        end
    end
    if neo.var.phase == "port" then NB.port_minute(NB.minute()) end
end)

-- ── the afternoon in port: whistles, sailing, the deadline ──────────────────
function NB.port_minute(m)
    local port = NB.port()
    local act = neo.var.act
    local sail = NB.min_of(port.sail)
    if act == 5 then
        NB.museum_minute(m)
        return
    end
    if m >= sail - 30 and not neo.flag["whistle1_" .. act] then
        neo.flag["whistle1_" .. act] = true
        neo.sound("sounds/whistle.wav")
        neo.say("narrator", "The ship's whistle: one long blast.")
        neo.say("tove_pa", "Thirty minutes to sailing.")
    end
    if m >= sail - 10 and not neo.flag["whistle2_" .. act] then
        neo.flag["whistle2_" .. act] = true
        neo.sound("sounds/whistle.wav", { loops = 2 })
        neo.say("narrator", "The ship's whistle: two blasts.")
        neo.say("tove_pa", "Ten minutes. All aboard, please.")
    end
    if m >= sail and not NB.relaxed() then
        if NB.ashore() then
            NB.lose(NB.TEXT.L1)
        else
            NB.sail()
        end
    end
end

-- ── losing ──────────────────────────────────────────────────────────────────
function NB.lose(text)
    neo.var.lost = true
    neo.lose(text)
end

-- ── photos, knowledge, documents ────────────────────────────────────────────
-- A photo: kept as a flag (ph_...), shown in the journal with its picture, and counted for the case summary.
NB.PHOTOS = {
    ph_handover = { "photos/handover.png", "The handover on the gangway: red wax seals, crisp; a post office knot." },
    ph_brick = { "pictures/c_brick.png", "Midnight: the brick parcel. Soft, smeared wax; a strange knot; today's Silvik paper." },
    ph_knotboard = { "pictures/c_knotboard.png", "The Silvik Net Loft's knot board: twelve knots, all labeled." },
    ph_postoffice = { "photos/postoffice.png", "Brannfjord's old post office, 1890. A carved posthorn over the door." },
    ph_oldcodes = { "photos/oldcodes.png", "Old route codes, 1952-2009. KH-07: Kvalhamn, to be called for." },
    ph_vestby_window = { "photos/vestby_window.png", "K. Vestby, Antiques: a framed letter, 'With thanks for discreet services. The Rask Coastal Line, 2019.'" },
    ph_poster = { "pictures/c_poster.png", "The lounge poster: 'Rask of the Gerda: the Rescue, 21 August 1901.'" },
    ph_painting = { "pictures/c_painting.png", "The rescue painting at Kalvoy light. Bigger than the poster: a whole headland on the left." },
    ph_lunds_table = { "photos/lunds_table.png", "Dagny's photo, 21:02: the captain's table. Captain Lidal's chair is empty." },
    ph_lunds_stern = { "photos/lunds_stern.png", "Dagny's photo, 21:10: the stern, and one lit porthole low on the hull, with someone at it." },
    ph_log1901 = { "photos/log1901.png", "The Lysnes station log, 18 August 1901: 'Eleven Fulmar men alive at Sisters Cove. Send ship. N. Aune.'" },
    ph_grave = { "photos/grave.png", "Lysnes churchyard: 'Nils Aune 1872-1938. Han bar dem heim.' He brought them home." },
    ph_engraving = { "pictures/c_engraving.png", "Under the plate: 'Spire 60. Seal Skerry 310. N.A. went for help, 14 Aug 1901. He brought us home.'" },
    ph_record = { "pictures/doc_record.png", "The cairn record, signed by all eleven: 'N. Aune brought us home. A. Morkedal, leader.'" },
}
NB.PHOTO_ORDER = { "ph_handover", "ph_poster", "ph_knotboard", "ph_brick", "ph_postoffice", "ph_oldcodes", "ph_vestby_window",
    "ph_lunds_table", "ph_lunds_stern", "ph_painting", "ph_log1901", "ph_grave", "ph_engraving", "ph_record" }
NB.PHOTO_NAMES = {
    ph_handover = "The handover", ph_brick = "The brick", ph_knotboard = "Knot board", ph_postoffice = "Post office",
    ph_oldcodes = "Old codes", ph_vestby_window = "Vestby's window", ph_poster = "Lounge poster", ph_painting = "The painting",
    ph_lunds_table = "Captain's table", ph_lunds_stern = "The stern", ph_log1901 = "Station log", ph_grave = "The grave",
    ph_engraving = "The engraving", ph_record = "Cairn record",
}

function NB.photo(id)
    if neo.flag[id] then return false end
    neo.flag[id] = true
    neo.sound("sounds/shutter.wav")
    local p = NB.PHOTOS[id]
    neo.journal.add(id, p[2], { photo = p[1], alt = NB.PHOTO_NAMES[id] })
    return true
end

-- Knowledge: a flag (k_...), with a journal line the first time.
function NB.know(id, text)
    if neo.flag[id] then return false end
    neo.flag[id] = true
    if text then neo.journal.add(id, text) end
    return true
end

-- Key knowledge counted in the case summary.
NB.KEY_KNOWLEDGE = { "k_window", "k_knot_packet", "k_eskil_parcel", "k_masterkey", "k_hoist", "k_kari_grandson",
    "k_telegram1901", "k_plate_secret" }

-- ── the parts every scene shares ────────────────────────────────────────────
-- The casebook: a small place in every main scene's corner, opening Margo's photos, the timeline and documents.
local CASEBOOK = { id = "casebook", label = "Casebook", rect = { 1176, 540, 92, 83 }, shape = "note", color = "brass",
    draw = true, pointer = "use", when = function() return neo.flag.ph_handover end,
    on_click = function() NB.casebook() end }

-- A scene of the game: the casebook added (unless it is a close-up), and entering it reported to the day's rules.
function NB.scene(id, def)
    if not def.closeup then
        def.places = def.places or {}
        table.insert(def.places, CASEBOOK)
    end
    local enter = def.on_enter
    def.on_enter = function(d)
        if enter then enter(d) end
        NB.entered(id)
    end
    neo.scene(id, def)
end

-- A conversation of the game: the day's progress checked once it ends.
function NB.conversation(id, def)
    local done = def.on_end
    def.on_end = function()
        if done then done() end
        NB.progress()
    end
    neo.conversation(id, def)
end

-- A person in a scene: a sketched figure, also drawn over a picture, there while `here` holds.
function NB.person(id, label, rect, talk, here, color)
    local place = { id = id, label = label, rect = rect, shape = "person", color = color, draw = true, when = here,
        pointer = "talk" }
    if type(talk) == "function" then
        place.on_click = function() neo.talk(talk()) end
    else
        place.talk = talk
    end
    return place
end

-- A person's place shown by their schedule (the manifest's "schedules"): there only while it puts them there.
function NB.scheduled(who, place)
    place.who = who
    return place
end

-- Lines said in turn: { {"who", "text"}, ... }.
function NB.lines(list)
    for _, l in ipairs(list) do
        if type(l) == "string" then neo.say("player", l) else neo.say(l[1], l[2], { filter = l.filter }) end
    end
end

-- What happens on entering a scene: night patrols, calls waiting, scripted evenings.
NB.on_enter = {}
function NB.entered(id)
    for _, f in ipairs(NB.on_enter) do
        if f(id) then return end
    end
end
