-- Part of the Krolmeister Project (2019-2026).
-- The Northbound Mail: the ship. Margo's cabin, the corridors, the lounge and the saloon, the purser's office, the mail
-- deck, the aft deck, the bridge wing and the radio room. Who is where depends on the day and its part
-- (neo.var.act, neo.var.phase).

local function act() return neo.var.act or 1 end
local function phase() return neo.var.phase or "morning" end
local function is(a, p) return act() == a and (p == nil or phase() == p) end
local function day() return phase() == "morning" or phase() == "port" end
local function night() return phase() == "night" or phase() == "night1" or phase() == "night4" end
local function say(t) neo.say("player", t) end

-- ── Margo's cabin ───────────────────────────────────────────────────────────
NB.scene("s_cabin", {
    title = "Cabin 214",
    picture = function()
        if night() then return "pictures/cabin_night.png" end
        if phase() == "evening" then return "pictures/cabin_evening.png" end
        return "pictures/cabin_day.png"
    end,
    description = "A narrow cabin of white-painted steel and old teak. Two bunks, a brass porthole, a framed card " ..
        "about the ship's bells, and a heavy cream telephone.",
    places = {
        { id = "bunk", label = "Bunk", rect = { 40, 324, 400, 252 }, shape = "bed", on_click = function() NB.bunk() end },
        { id = "porthole", label = "Porthole", rect = { 540, 162, 200, 180 }, shape = "window",
          look = function()
              if night() then return "Black water. A light far off." end
              if phase() == "port" then return "The quay at " .. NB.port().name .. ", right outside." end
              return "Open sea, gray-green, going by."
          end },
        { id = "bellcard", label = "Bell card", rect = { 900, 144, 240, 144 }, shape = "picture",
          on_click = function()
              if NB.know("k_bells", "The bell card: one bell half an hour into a watch, up to eight at its end. Watches start at 00, 04, 08, 12, 16, 20.") then
                  neo.tasks.done("bells")
              end
              NB.doc("bellcard")
          end },
        { id = "desk", label = "Desk", rect = { 860, 468, 300, 126 }, shape = "desk", on_click = function() NB.casebook() end },
        { id = "telephone", label = "Telephone", rect = { 920, 369, 160, 81 }, shape = "phone",
          on_click = function() NB.phone() end },
        { id = "listen", label = "Listen at the door", rect = { 500, 540, 300, 72 }, shape = "door", draw = true,
          when = function() return phase() == "night" end,
          on_click = function() NB.wait(30) end },
        { id = "door", label = "Door", rect = { 1200, 72, 80, 432 }, shape = "door", draw = true, pointer = "go",
          on_click = function() neo.go("s_corridor_aft") end },
    },
})

-- ── the cabin deck, aft ─────────────────────────────────────────────────────
NB.scene("s_corridor_aft", {
    title = "Cabin Deck, Aft",
    color = "cream",
    description = function()
        if night() then
            return "The aft corridor at night: brass handrails glinting, the engine's hum, doors 214, 216, 220 and 222 shut tight."
        end
        return "A long corridor of cream paint and brass handrails, faintly humming with the engine. Doors 214, 216, " ..
            "220, 222. A stair climbs to the lounge and saloon; a heavy door at the end opens on the aft deck."
    end,
    places = {
        { id = "d214", label = "214", rect = { 60, 216, 140, 306 }, shape = "door", go = "s_cabin" },
        { id = "d216", label = "216, Edmund", rect = { 240, 216, 140, 306 }, shape = "door",
          look = function()
              if night() then return "Snoring. Fondly." end
              if act() == 4 and phase() == "port" then return "He's gone ashore already. Lysnes, he said." end
              return "No answer. He'll be in the lounge, or wherever there's coffee."
          end },
        { id = "d220", label = "220, Captain Lidal", rect = { 420, 216, 140, 306 }, shape = "door",
          look = function()
              if night() then return "A radio murmurs the shipping forecast." end
              return "No answer."
          end },
        { id = "d222", label = "222, the Lunds", rect = { 600, 216, 140, 306 }, shape = "door",
          look = function()
              if act() >= 3 then return "The cabin is empty now." end
              return "Giggling behind the door. Honeymooners."
          end },
        { id = "stairs", label = "Stairs up", rect = { 780, 234, 160, 288 }, shape = "stairs", pointer = "go",
          on_click = function()
              if night() then return say("The lounge is locked at night.") end
              if is(2, "morning") then return neo.go("s_saloon") end
              if is(1, "evening") then return neo.go("s_saloon") end
              neo.go("s_lounge", "forward")
          end },
        { id = "saloon", label = "Dining saloon", rect = { 780, 540, 160, 90 }, shape = "sign", pointer = "go",
          when = function() return not night() end, go = "s_saloon" },
        { id = "aftdeck", label = "Aft deck", rect = { 980, 216, 140, 306 }, shape = "door", pointer = "go",
          on_click = function()
              if night() then return say("Locked at night.") end
              neo.go("s_deck_aft")
          end },
        { id = "forward", label = "Forward", rect = { 280, 558, 280, 72 }, shape = "exit", pointer = "go",
          go = "s_corridor_fore" },
    },
})

-- ── the cabin deck, forward ─────────────────────────────────────────────────
NB.scene("s_corridor_fore", {
    title = "Cabin Deck, Forward",
    color = "sand",
    description = function()
        if night() then
            return "The forward corridor at night. A single bulb burns over the linen locker. The purser's counter is shuttered."
        end
        return "The corridor runs on past cabins 231, 233 and 235 to the purser's counter. A narrow stair goes down to " ..
            "the mail deck; a door leads up to the bridge wing."
    end,
    places = {
        { id = "d231", label = "231, Maren", rect = { 40, 198, 120, 288 }, shape = "door",
          look = function()
              if night() then return "Silence. Maybe she's sleeping. Maybe not." end
              return "No answer. She's out pacing somewhere."
          end },
        { id = "d233", label = "233, Runa", rect = { 180, 198, 120, 288 }, shape = "door", look = "Humming behind the door." },
        { id = "d235", label = "235", rect = { 320, 198, 120, 288 }, shape = "door",
          on_click = function() NB.door235() end },
        NB.person("maren", "Maren Holt", { 40, 270, 120, 270 }, function()
            return act() == 2 and "d2_maren" or "d4_maren"
        end, function() return (act() == 2 or act() == 4) and phase() == "morning" end, "rose"),
        { id = "counter", label = "Purser's counter", rect = { 480, 306, 220, 198 }, shape = "counter", pointer = "go",
          on_click = function()
              if night() then return say("Shuttered.") end
              neo.go("s_purser")
          end },
        { id = "locker", label = "Linen locker", rect = { 480, 180, 220, 108 }, shape = "cabinet",
          when = function() return phase() == "night" end,
          on_click = function()
              say("In I go. It smells of starch.")
              neo.go("s_locker")
          end },
        { id = "down", label = "Stairs down", rect = { 740, 252, 140, 270 }, shape = "stairs", pointer = "go",
          on_click = function()
              if phase() == "night" or phase() == "night1" then return neo.go("s_lower") end
              if phase() == "evening" and act() == 4 then return neo.go("s_mailroom") end
              say("Crew only. Ask the purser.")
          end },
        { id = "radio", label = "Radio room", rect = { 900, 252, 120, 270 }, shape = "door", pointer = "go",
          when = function() return act() >= 2 end, on_click = function() neo.go("s_radio") end },
        { id = "bridge", label = "Bridge wing", rect = { 1040, 252, 120, 270 }, shape = "door", pointer = "go",
          on_click = function()
              if night() then return say("Crew only. Especially at night.") end
              if act() == 5 or (act() == 3 and neo.flag.f_d3_bridge) then return neo.go("s_bridgewing") end
              say("Crew only.")
          end },
        { id = "gangway", label = "Gangway", rect = { 900, 540, 240, 79 }, shape = "exit", pointer = "go",
          when = function() return phase() == "port" end, on_click = function() NB.gangway_aboard() end },
        { id = "aft", label = "Aft", rect = { 120, 540, 240, 79 }, shape = "exit", pointer = "go", go = "s_corridor_aft" },
    },
})

-- Cabin 235: Mr. Vestby's from the second day. At night the door does not latch unless it is lifted.
function NB.door235()
    if act() < 2 then return say("An empty cabin. Booked from Brannfjord, says the card.") end
    if phase() ~= "night" or act() ~= 3 then
        if night() then return say("Locked. A light under the door.") end
        return say("\"Do not disturb.\" In very neat capitals.")
    end
    if NB.vestby_at(NB.minute()) == "s_vestby_cabin" then
        return say("A pen scratches behind the door. He's in there.")
    end
    if neo.flag.f_eskil_latch or neo.flag.f_latch_struggle then
        if neo.flag.f_eskil_latch then say("Lift and turn. It opens.") else say("Lift... turn... there.") end
        return neo.go("s_vestby_cabin")
    end
    neo.flag.f_latch_struggle = true
    say("Locked... though the latch feels loose. If I lift it while I turn...")
end

-- The ship's gangway in port: ashore, or stay aboard until she sails.
function NB.gangway_aboard()
    if act() == 5 then
        if not neo.flag.f_knife then return neo.talk("d5_lidal_gangway") end
        return neo.go(NB.port().first)
    end
    neo.talk("gangway_aboard")
end
NB.conversation("gangway_aboard", {
    start = "ask",
    nodes = {
        ask = {
            say = function() return { { "narrator", "The gangway, down to the quay at " .. NB.port().name .. "." } } end,
            replies = {
                { "Go ashore.", quiet = true, done = true, run = function() neo.go(NB.port().first) end },
                { "Stay aboard till we sail.", done = true,
                  when = function() local e = NB.port().errand; return not e or neo.flag[e] end,
                  run = function() NB.sail() end },
                { "Not yet.", quiet = true, done = true },
            },
        },
    },
})

-- The linen locker: hidden from the watchman.
NB.scene("s_locker", {
    title = "Linen Locker",
    color = "ink",
    description = "Dark, close, and smelling of starch. Through the slats, a stripe of the corridor's light.",
    places = {
        { id = "wait", label = "Wait and listen", rect = { 400, 288, 480, 108 }, shape = "panel",
          on_click = function() NB.wait(30) end },
        { id = "out", label = "Come out", rect = { 480, 450, 320, 108 }, shape = "door", pointer = "go",
          go = "s_corridor_fore" },
    },
})

-- ── the purser's office ─────────────────────────────────────────────────────
NB.scene("s_purser", {
    title = "Purser's Office",
    color = "sage",
    description = "A tiny office behind the counter: pigeonholes, a ledger the size of a paving stone, a glass-fronted " ..
        "key cabinet, and a loudspeaker microphone on a goose-neck. A pot of very strong coffee on a hot plate.",
    places = {
        NB.person("tove", "Tove Hammarberg", { 540, 216, 160, 342 }, function()
            if act() == 1 then return "d1_tove_office" end
            if act() == 2 then return "d2_tove" end
            if act() == 4 then return "d4_tove" end
            return "tove_busy"
        end, function() return day() end, "teal"),
        { id = "regbook", label = "Registered mail book", rect = { 60, 360, 240, 126 }, shape = "note",
          when = function() return act() >= 2 end, on_click = function() NB.doc("regbook") end },
        { id = "watchlog", label = "Watch log", rect = { 320, 396, 180, 108 }, shape = "note",
          when = function() return neo.flag.k_watchlog end, on_click = function() NB.doc("watchlog") end },
        { id = "keys", label = "Key cabinet", rect = { 800, 198, 200, 216 }, shape = "cabinet",
          on_click = function()
              say("The cage key hangs here. The cabinet lock is as old as the ship.")
              if neo.flag.f_d2_tove_keys then
                  NB.know("k_office_lock", "Tove's office and her key cabinet: old locks, fitted long before 2018. A master key from those days opens them.")
              end
          end },
        { id = "leave", label = "Leave", rect = { 1040, 468, 200, 72 }, shape = "exit", pointer = "go", go = "s_corridor_fore" },
    },
})

-- ── the mail deck ───────────────────────────────────────────────────────────
NB.scene("s_lower", {
    title = "Mail Deck Corridor",
    color = "sage",
    description = "Steel walls painted a hospital green, a deck that thrums underfoot, a smell of diesel and old paper. " ..
        "At the foot of the stairs, a wooden stool. The mail room door has a small wired-glass window.",
    places = {
        { id = "door", label = "Mail room door", rect = { 600, 198, 220, 342 }, shape = "door", on_click = function() NB.mailroom_door() end },
        { id = "porthole", label = "Porthole", rect = { 940, 216, 140, 126 }, shape = "window",
          on_click = function()
              say("From outside, this would be the only lit porthole on the deck.")
              if neo.flag.ph_lunds_stern or neo.flag.k_porthole_heard then
                  NB.know("k_porthole_mailroom", "The lit porthole in Dagny's stern photo, 21:10: the mail room's. Someone was in there in the window.")
              end
          end },
        { id = "stool", label = "Stool", rect = { 240, 396, 140, 144 }, shape = "chair",
          look = function()
              if night() then return "Still warm." end
              return "Mr. Strand's stool. From four bells, all night."
          end },
        { id = "up", label = "Stairs up", rect = { 40, 198, 160, 342 }, shape = "stairs", pointer = "go", go = "s_corridor_fore" },
    },
})

function NB.mailroom_door()
    if phase() == "night1" then return neo.go("s_mailroom") end
    if phase() == "night" and act() == 2 then
        local m = NB.minute() % 1440
        if m >= NB.min_of("22:34") and m < NB.min_of("23:04") then return neo.go("s_mailroom_watch") end
        if m >= NB.min_of("23:04") and m < NB.min_of("23:59") then
            say("Unlatched. Someone's been in.")
            return neo.go("s_mailroom")
        end
        return say("Locked.")
    end
    say("Locked.")
end

NB.scene("s_mailroom", {
    title = "Mail Room",
    picture = function()
        if phase() == "night1" then return "pictures/mailroom_brick.png" end
        if phase() == "night" then return "pictures/mailroom_dark.png" end
        return "pictures/mailroom.png"
    end,
    description = "A low room lined with wooden racks of parcels and canvas sacks with brass seals. A wire cage holds " ..
        "the registered mail. A sorting table under a lamp; a chart of route codes on the bulkhead.",
    places = {
        { id = "racks", label = "Parcel racks", rect = { 40, 126, 380, 504 }, shape = "shelf",
          on_click = function()
              if act() == 4 and phase() == "evening" then return NB.sorting() end
              say("Ordinary parcels, waiting for their ports. Tove searched them for the museum label. Nothing.")
          end },
        { id = "chart", label = "Route code chart", rect = { 460, 90, 300, 162 }, shape = "picture",
          on_click = function()
              NB.know("k_routecodes", "The route code chart: KVH-1 Kvalhamn town, KVH-2 harbor district, KVH-R rural boxes, KVH-PR to be called for.")
              NB.doc("routechart")
          end },
        { id = "cage", label = "Cage", rect = { 820, 108, 340, 360 }, shape = "cabinet",
          on_click = function()
              if phase() == "night1" and neo.flag.f_n1_discovery then return neo.push("c_brick") end
              say("Padlocked.")
          end },
        { id = "table", label = "Sorting table", rect = { 440, 450, 440, 144 }, shape = "table",
          on_click = function()
              if act() == 4 and phase() == "evening" then return NB.sorting() end
              say("Tove's sorting table. Neat as a chessboard.")
          end },
        { id = "query", label = "Query shelf", rect = { 940, 504, 160, 72 }, shape = "shelf",
          when = function() return neo.flag["solved.sorting"] end,
          on_click = function() neo.go("c_query") end },
        { id = "card", label = "Something on the floor", rect = { 600, 612, 140, 54 }, shape = "note", draw = true,
          when = function() return phase() == "night" and act() == 2 and not neo.flag.f_vestby_card end,
          on_click = function()
              neo.flag.f_vestby_card = true
              say("Searched. Everything moved an inch. And on the floor, a card: \"K. VESTBY, ANTIQUES.\"")
              NB.n2_done()
          end },
        NB.person("tove", "Tove", { 280, 270, 120, 306 }, "d4_sorting_more",
            function() return act() == 4 and phase() == "evening" end, "teal"),
        { id = "door", label = "Door", rect = { 1184, 162, 96, 360 }, shape = "door", draw = true, pointer = "go",
          on_click = function()
              if act() == 4 and phase() == "evening" and not neo.flag.f_engraving_photo then
                  return say("Not now. Tove needs me, and the mail won't sort itself.")
              end
              neo.go("s_lower")
          end },
    },
})

-- ── the lounge ──────────────────────────────────────────────────────────────
NB.scene("s_lounge", {
    title = "Observation Lounge",
    facings = {
        {
            id = "forward",
            picture = function()
                if phase() == "evening" then return "pictures/lounge_forward_evening.png" end
                return "pictures/lounge_forward.png"
            end,
            description = "A curved wall of windows over the bow, worn leather armchairs, and Captain Lidal's chair with wood shavings around it.",
            places = {
                { id = "windows", label = "Windows", rect = { 80, 36, 1120, 216 }, shape = "window",
                  look = function()
                      if phase() == "port" then return "The quay at " .. NB.port().name .. ", gulls on every bollard." end
                      if phase() == "evening" then return "Long blue evening light over the fells." end
                      return "Gray-green water and steep green folds of coast, sliding by."
                  end },
                { id = "shavings", label = "Wood shavings", rect = { 880, 603, 260, 54 }, shape = "item", color = "cream", draw = true,
                  on_click = function()
                      if act() == 1 then
                          say("He's carving something small. A seal? A stamp?")
                      else
                          say("The carving's gone. Just the shavings.")
                      end
                      NB.know("k_carving")
                  end },
                { id = "stairs", label = "Stairs down", rect = { 360, 621, 240, 61 }, shape = "exit", draw = true,
                  pointer = "go", go = "s_corridor_aft" },
                NB.person("edmund", "Edmund", { 160, 288, 140, 324 }, function()
                    if act() == 1 then return "d1_edmund_lounge" end
                    if act() == 3 and phase() == "evening" then return "d3_edmund_evening" end
                    return "edmund_chat"
                end, function()
                    return (act() == 1 and phase() == "morning") or (act() == 3 and phase() ~= "port") or
                        (act() == 4 and phase() == "morning") or (act() == 2 and phase() == "evening")
                end, "orange"),
                NB.person("lunds", "The Lunds", { 520, 306, 220, 306 }, "d1_lunds",
                    function() return act() == 1 and phase() == "morning" end, "plum"),
                NB.person("lidal", "Captain Lidal", { 940, 270, 140, 324 }, function()
                    if act() == 1 then return "d1_lidal_lounge" end
                    if act() == 3 then return "d3_lidal_morning" end
                    return "d4_lidal"
                end, function() return (act() == 1 or act() == 3 or act() == 4) and phase() == "morning" end, "sky"),
            },
        },
        {
            id = "aft",
            picture = function()
                if act() == 2 and phase() == "evening" then return "pictures/lounge_aft_music.png" end
                return "pictures/lounge_aft.png"
            end,
            description = "A small stage with a piano, a bookshelf, and a big framed poster of the rescue painting under the Rask Line crest.",
            places = {
                { id = "bookshelf", label = "Bookshelf", rect = { 40, 90, 180, 450 }, shape = "bookcase",
                  on_click = function()
                      NB.know("k_rescue_year")
                      NB.doc("official")
                  end },
                { id = "poster", label = "Poster", rect = { 700, 90, 380, 234 }, shape = "painting", zoom = "c_poster" },
                NB.person("runa", "Runa", { 320, 306, 140, 306 }, function()
                    if act() == 1 then return "d1_runa_lounge" end
                    if act() == 2 then return "d2_runa_after" end
                    return "d4_runa"
                end, function()
                    return (act() == 1 or act() == 3 or act() == 4) and phase() == "morning" or (act() == 2 and phase() == "evening")
                end, "green"),
                NB.person("vestby", "Mr. Vestby", { 840, 342, 140, 288 }, function()
                    if act() == 2 then return "d2_vestby_music" end
                    if act() == 3 then return "d3_vestby_morning" end
                    return "d4_vestby"
                end, function()
                    return (act() == 2 and phase() == "evening") or ((act() == 3 or act() == 4) and phase() == "morning")
                end, "silver"),
                { id = "stairs", label = "Stairs down", rect = { 1090, 162, 80, 360 }, shape = "stairs", draw = true, pointer = "go",
                  go = "s_corridor_aft" },
            },
        },
    },
})

-- ── the dining saloon ───────────────────────────────────────────────────────
NB.scene("s_saloon", {
    title = "Dining Saloon",
    picture = function()
        if phase() == "evening" then return "pictures/saloon_dinner.png" end
        return "pictures/saloon_breakfast.png"
    end,
    description = "White tablecloths, round portholes, and a ship's bell in brass on a teak post by the door.",
    places = {
        { id = "bell", label = "Ship's bell", rect = { 1080, 198, 120, 324 }, shape = "clock",
          on_click = function()
              NB.ring_bells(1)
              say("Polished till it glows. It's rung every half hour, day and night.")
              NB.know("k_bells", "The ship's bell: struck every half hour. One bell half an hour into a watch, up to eight at its end.")
          end },
        NB.person("edmund", "Edmund", { 280, 306, 120, 270 }, "d2_edmund_breakfast", function() return is(2, "morning") end, "orange"),
        NB.person("lidal", "Captain Lidal", { 440, 297, 120, 279 }, "d2_lidal_breakfast", function() return is(2, "morning") end, "sky"),
        NB.person("runa", "Runa", { 600, 306, 120, 270 }, "d2_runa_breakfast", function() return is(2, "morning") end, "green"),
        NB.person("lunds", "The Lunds", { 760, 297, 220, 279 }, "d2_lunds_breakfast", function() return is(2, "morning") end, "plum"),
        { id = "door", label = "Door", rect = { 20, 144, 140, 432 }, shape = "door", draw = true, pointer = "go", go = "s_corridor_aft" },
    },
})

-- ── the aft deck ────────────────────────────────────────────────────────────
NB.scene("s_deck_aft", {
    title = "Aft Deck",
    color = "sea",
    description = "Green-painted steel, coils of rope, a pair of mooring bitts, and the ship's wake unrolling white " ..
        "behind. Gulls hang in the wind. A rope-end is lashed to the rail with half a dozen practice knots.",
    places = {
        NB.person("eskil", "Eskil", { 520, 234, 140, 342 }, function()
            if act() == 1 then return "d1_eskil" end
            if act() == 2 then return "d2_eskil" end
            if act() == 3 and not neo.flag.f_flags_done then return "d3_eskil_morning" end
            return "d3_eskil_after"
        end, function()
            if act() == 3 and neo.flag.f_d3_bridge and not neo.flag.f_flags_done then return false end
            return day() and act() <= 4
        end, "yellow"),
        { id = "knots", label = "Practice knots", rect = { 760, 306, 280, 108 }, shape = "panel", color = "sand",
          look = function()
              if neo.flag.f_knot_matched then return "Eskil's Packet Hitch is the only one he got wrong." end
              return "Reef knots, bowlines, a clove hitch. Someone's been practicing."
          end },
        { id = "wake", label = "Wake", rect = { 120, 306, 320, 108 }, shape = "water",
          look = "The wake unrolls behind us like a white road." },
        { id = "door", label = "Door", rect = { 1080, 198, 140, 342 }, shape = "door", pointer = "go", go = "s_corridor_aft" },
    },
})

-- ── the bridge wing ─────────────────────────────────────────────────────────
NB.scene("s_bridgewing", {
    title = "Bridge Wing",
    picture = function()
        if act() == 5 then return "pictures/bridgewing_day5.png" end
        return "pictures/bridgewing_day3.png"
    end,
    description = "An open wing of the bridge high above the water: a chart table, a flag locker, a halyard to the yardarm.",
    places = {
        { id = "locker", label = "Flag locker", rect = { 60, 216, 300, 324 }, shape = "cabinet",
          on_click = function()
              if act() == 3 and not neo.flag.f_flags_done then return NB.flags() end
              say("Twelve flags in their pigeonholes, folded just so.")
          end },
        { id = "halyard", label = "Halyard", rect = { 600, 36, 80, 432 }, shape = "panel", color = "cream",
          on_click = function()
              if act() == 3 and not neo.flag.f_flags_done then return NB.flags() end
              say("The halyard to the yardarm. Nothing flying now.")
          end },
        { id = "chart", label = "Chart table", rect = { 840, 423, 340, 144 }, shape = "table",
          on_click = function()
              if act() == 5 and neo.flag.f_d5_lidal_chart and not neo.flag.f_chart_solved then return NB.chart() end
              if act() == 5 and not neo.flag.f_chart_solved then return neo.talk("d5_lidal_chart") end
              say("Today's chart. Don't touch.")
          end },
        { id = "binoculars", label = "Binoculars", rect = { 940, 360, 120, 54 }, shape = "item", color = "ink",
          on_click = function()
              if act() == 3 and not neo.flag.f_flags_done then return NB.flags() end
              say("Gulls. More gulls. A fishing boat.")
          end },
        NB.person("officer", "Officer of the watch", { 400, 288, 120, 306 }, "officer", nil, "steel"),
        NB.person("eskil", "Eskil", { 720, 288, 120, 306 }, function()
            if neo.flag.f_flags_done then return "d3_eskil_after" end
            return "d3_eskil_flags"
        end, function() return act() == 3 end, "yellow"),
        NB.person("lidal", "Captain Lidal", { 720, 288, 120, 306 }, "d5_lidal_chart", function() return act() == 5 end, "sky"),
        { id = "back", label = "Back", rect = { 1180, 72, 92, 360 }, shape = "door", draw = true, pointer = "go", go = "s_corridor_fore" },
    },
})

-- ── the radio room ──────────────────────────────────────────────────────────
NB.scene("s_radio", {
    title = "Radio Room",
    color = "steel",
    description = "A cupboard of a room full of humming gray sets, a clock with red sectors, and a pad of telegram " ..
        "forms. A sign: \"Passengers: leave forms in the tray.\" On the bench, the ship-to-shore receiver, its " ..
        "loudspeaker hissing softly.",
    places = {
        { id = "receiver", label = "Receiver", rect = { 240, 126, 600, 162 }, shape = "machine",
          on_click = function() NB.receiver() end },
        { id = "forms", label = "Telegram forms", rect = { 240, 306, 280, 144 }, shape = "note",
          on_click = function() NB.telegraph() end },
        { id = "tray", label = "Tray", rect = { 600, 342, 240, 108 }, shape = "box", on_click = function() NB.tray() end },
        { id = "back", label = "Back", rect = { 1040, 216, 160, 324 }, shape = "door", pointer = "go", go = "s_corridor_fore" },
    },
})

-- ── Mr. Vestby's cabin, night 3 ─────────────────────────────────────────────
NB.scene("s_vestby_cabin", {
    title = "Cabin 235",
    color = "plum",
    description = "Cabin 235 smells of shoe polish and lemon sweets. A leather attache case on the lower bunk; on the " ..
        "desk, a blank notepad, a fountain pen, and a folded timetable.",
    places = {
        { id = "notepad", label = "Notepad", rect = { 540, 360, 180, 108 }, shape = "note",
          look = "Blank. Whatever he hears in the radio room, he doesn't write it down here." },
        { id = "case", label = "Attache case", rect = { 80, 360, 320, 162 }, shape = "luggage",
          on_click = function() NB.case() end },
        { id = "timetable", label = "Timetable", rect = { 760, 378, 160, 90 }, shape = "note",
          look = "He's circled Kvalhamn, 16:00." },
        { id = "wardrobe", label = "Wardrobe", rect = { 960, 162, 180, 360 }, shape = "cabinet",
          look = "Three identical gray suits." },
        { id = "door", label = "Door", rect = { 40, 558, 280, 72 }, shape = "exit", pointer = "go", go = "s_corridor_fore" },
    },
})

-- ── the night patrol's view of the mail room, night 2 ────────────────────────
NB.scene("s_mailroom_watch", {
    title = "Mail Room (through the door's window)",
    picture = "pictures/mailroom_watch.png",
    description = "Through the wired glass: a dark room, and a flashlight beam crawling over the racks.",
    on_enter = function()
        if neo.flag.f_n2_watched then return end
        neo.flag.f_n2_watched = true
        neo.say("narrator", "A flashlight beam crawls over the racks.")
        neo.say("narrator", "Vestby, in gloves, lifting the registered sacks. Not the parcel racks. Just the registered mail.")
        neo.say("vestby", "(whispering) Where would a fool put it...")
        NB.n2_done()
    end,
    places = {
        { id = "wait", label = "Keep watching", rect = { 460, 540, 360, 79 }, shape = "panel", draw = true,
          on_click = function() NB.wait(30) end },
        { id = "back", label = "Step back from the door", rect = { 40, 540, 380, 79 }, shape = "exit", draw = true, pointer = "go",
          go = "s_lower" },
    },
})

function NB.n2_done()
    if neo.flag.f_n2_done then return end
    neo.flag.f_n2_done = true
    neo.tasks.done("night2")
    NB.know("k_vestby_search", "Night 2: Mr. Vestby searched the mail room. The registered mail, not the parcel racks.")
end

-- ── the lounge poster, close up ─────────────────────────────────────────────
NB.scene("c_poster", {
    title = "The lounge poster",
    closeup = true,
    picture = "pictures/c_poster.png",
    places = {
        { id = "photo", label = "Photograph", rect = { 500, 612, 280, 72 }, shape = "picture", draw = true,
          on_click = function()
              if not NB.photo("ph_poster") then return neo.say("player", "Already in the journal.") end
              neo.say("player", "\"Rask of the Gerda: the Rescue, 21 August 1901.\" For the show. Though the poster's cut off on the left.")
              NB.know("k_rescue_year", "The lounge poster's caption: the rescue was on 21 August 1901.")
          end },
    },
})
