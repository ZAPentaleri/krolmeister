-- Part of the Krolmeister Project (2019-2026). MIT license.
-- The rest of the house, as sketch scenes: the entrance hall, the upstairs landing, the guest room, the parlor (and
-- its music box, a picture), the archive, the kitchen and its dumbwaiter hatch, the lawn, the service passage and
-- the serving pantry. What changes by day and night is in each scene's description and its places' conditions.

local F, V = neo.flag, neo.var
local function say(t) neo.say("player", t) end
local function act1() return L.is("act1", "debrief") end
local function daytime() return L.is("day2", "day3") end

-- ── the entrance hall ───────────────────────────────────────────────────────
L.scene("lobby", {
    title = "Entrance Hall",
    description = function()
        if act1() then
            return "A tall hall of dark oak, lit by a chandelier of brass gears. A table holds a sign-in book, a basket for phones and a little brass bell. Across the hall a green door wears a painted sign: THE INVENTOR'S STUDY."
        elseif L.night() then
            return "The hall is blue with moonlight. The gear chandelier is dark and the tall windows rattle in the wind. Somewhere a clock ticks louder than it should."
        end
        return "Morning light falls across the oak floor. Ribbons and a LAUNCH FRIDAY banner hang over the stairs; Toby is testing a fog machine that coughs. The green study door stands open."
    end,
    color = function() return L.night() and "night" or "wood" end,
    on_enter = function()
        if L.is("night1") and not F.n1_gus then
            neo.talk("gus_night1")
        elseif L.is("night2") and F.n2_recorded and not F.n2_lobby_seen then
            F.n2_lobby_seen = true
            say("The study door's open. Toby locks it at six. Somebody has a key.")
        end
    end,
    places = {
        { id = "kitchen", label = "Kitchen corridor", rect = { 40, 198, 140, 414 }, shape = "door",
          when = function() return not act1() end,
          on_click = function()
              if L.is("night1", "night2") then return say("The kitchen's locked at night.") end
              neo.go("kitchen")
          end },
        { id = "toby", label = "Toby", rect = { 200, 270, 120, 324 }, shape = "person", color = "yellow",
          when = function() return (L.is("act1") and not F.a1_briefed) or daytime() end,
          on_click = function()
              if L.is("act1") then return neo.talk("toby_lobby") end
              neo.talk(L.is("day2") and "toby_day2" or "toby_day3")
          end },
        { id = "odile", label = "Odile", rect = { 340, 270, 120, 324 }, shape = "person", color = "plum",
          when = function() return (L.is("act1") and not F.a1_briefed) or daytime() end,
          on_click = function()
              if L.is("act1") then return neo.talk("odile_lobby") end
              neo.talk(L.is("day2") and "odile_day2" or "odile_day3")
          end },
        { id = "study_door", label = "Study door", rect = { 520, 180, 220, 414 }, shape = "door", color = "green",
          on_click = function()
              if L.is("act1") and not F.a1_briefed then return neo.say("toby", "Not yet! I haven't done my speech.") end
              neo.go("study")
          end },
        { id = "julian", label = "Julian", rect = { 780, 270, 120, 324 }, shape = "person", color = "silver",
          when = function() return L.is("act1") and not F.a1_briefed end, talk = "julian_lobby1" },
        { id = "sign_in", label = "Sign-in book", rect = { 920, 522, 220, 79 }, shape = "note",
          when = function() return L.is("act1") end,
          on_click = function()
              F.k_odile_name = true
              say("Two names so far: Margo Ashby, Odile Fairweather.")
          end },
        { id = "front_door", label = "Front door", rect = { 780, 180, 160, 270 }, shape = "door",
          when = function() return not act1() end,
          on_click = function()
              if L.night() then return say("Bolted for the night. And it's cold out there.") end
              neo.go("garden")
          end },
        { id = "gus", label = "Gus", rect = { 940, 270, 96, 324 }, shape = "person", color = "green",
          when = function() return L.is("night1") and not F.n1_gus end, talk = "gus_night1" },
        { id = "stairs", label = "Stairs up", rect = { 1048, 162, 200, 432 }, shape = "stairs",
          when = function() return not act1() end, go = "landing" },
    },
})

-- ── the upstairs landing ────────────────────────────────────────────────────
L.scene("landing", {
    title = "Upstairs Landing",
    description = function()
        local d = neo.text("A long landing with a worn runner. A tall clock with a painted moon face stands against the wall, ticking. Doors lead to the guest room, the parlor, the archive and the serving pantry; at the far end a narrow door is nailed shut over a wall of bricks.")
        if L.is("night3") and not F.case_open then d = d .. " " .. neo.text("Chisel blows ring out behind it, and dust sifts from under the door.") end
        return d
    end,
    color = function() return L.night() and "night" or "stone" end,
    back = "lobby",
    places = {
        { id = "tall_clock", label = "Tall clock", rect = { 60, 180, 120, 414 }, shape = "clock",
          on_click = function()
              if F.d2_gus_clocks and not F.k_clock_wire then
                  say("A wire comes out of the clock case and runs into the wall. Toward the parlor.")
                  return L.mark("k_clock_wire")
              end
              if F.k_clock_wire then return say("Tick, tock. And that wire into the wall, toward the parlor.") end
              say("A tall clock with a painted moon face. Ticking away.")
          end },
        { id = "guestroom", label = "Guest room", rect = { 220, 198, 160, 360 }, shape = "door", go = "guestroom" },
        { id = "parlor", label = "Parlor", rect = { 420, 198, 160, 360 }, shape = "door", color = "moss", go = "parlor" },
        { id = "archive", label = "Archive", rect = { 620, 198, 160, 360 }, shape = "door", color = "brick",
          on_click = function()
              if L.night() then return say("The archive's locked at night.") end
              neo.go("archive")
          end },
        { id = "pantry", label = "Serving pantry", rect = { 820, 198, 160, 360 }, shape = "door", color = "sand", go = "pantry" },
        { id = "attic_door", label = "Nailed door", rect = { 1020, 198, 180, 360 }, shape = "door", color = "brick",
          on_click = function()
              if L.is("night3") and F.race_started and not F.case_open then
                  say("(knocks) Julian?")
                  neo.sound("sounds/chisel.wav")
                  return neo.say("narrator", "[Silence. Then chink, chink, faster.]")
              end
              say("Nailed shut. Behind it, bricks. Somebody really meant it.")
          end },
    },
})

-- ── the guest room ──────────────────────────────────────────────────────────
L.scene("guestroom", {
    title = "The Guest Room",
    description = function()
        return neo.text(L.night() and
            "A small room under a sloping ceiling, with a brass bed, a washstand and Margo's backpack. A window looks out over the moor, where the moon makes the heather silver." or
            "A small room under a sloping ceiling, with a brass bed, a washstand and Margo's backpack. A window looks out over the moor, where the wind combs the heather.")
    end,
    color = function() return L.night() and "night" or "sage" end,
    back = "landing",
    places = {
        { id = "bed", label = "Bed", rect = { 140, 360, 440, 216 }, shape = "bed", on_click = function() L.bed() end },
        { id = "window", label = "Window", rect = { 720, 173, 260, 234 }, shape = "window",
          look = "The moor, as far as I can see. Not one light out there." },
        { id = "washstand", label = "Washstand", rect = { 640, 432, 180, 162 }, shape = "table",
          look = "A jug, a bowl, and a very small towel." },
        { id = "backpack", label = "Backpack", rect = { 1020, 450, 180, 144 }, shape = "luggage",
          look = "Spare batteries, a cardigan, and three granola bars. Margo's Detours is fully supplied." },
    },
})

-- ── the parlor and its music box ────────────────────────────────────────────
L.scene("parlor", {
    title = "The Parlor",
    description = "A green parlor with a square piano and a portrait of a bearded man holding a tin bird. On a round table sits a music box the size of a suitcase, its lid inlaid with a lark. The paneled wall behind it is thin enough to knock on.",
    color = function() return L.night() and "night" or "moss" end,
    back = "landing",
    on_enter = function() L.parlor_entered() end,
    places = {
        { id = "piano", label = "Square piano", rect = { 60, 324, 340, 252 }, shape = "table",
          look = "A square piano, badly out of tune. Josiah's? Probably everything here is Josiah's." },
        { id = "portrait", label = "Portrait", rect = { 500, 162, 220, 198 }, shape = "painting",
          look = "Josiah Hollin, 1910, holding a tin bird. He looks proud. And a little sad." },
        { id = "music_box", label = "Music box", rect = { 480, 414, 300, 144 }, shape = "box", color = "wood", go = "musicbox" },
        { id = "wall", label = "Paneled wall", rect = { 840, 162, 380, 414 }, shape = "panel", color = "moss",
          on_click = function()
              if L.night() then return say("Nothing now. But last time, the footsteps were right behind this wall.") end
              say("(knock) Hollow. There's space behind this.")
          end },
    },
})

L.scene("musicbox", {
    title = "The lark music box",
    picture = function() return L.box_playing() and "pictures/musicbox-playing.png" or "pictures/musicbox-closed.png" end,
    description = function()
        if L.box_playing() then
            return "The lid stands open. A brass cylinder turns, studded with pins in eight rows, a fine seam line running along it. The comb plays a bright, rising-and-falling call."
        end
        return "Up close the lid's lark is made of a dozen woods. The lid won't open; there's no keyhole at all."
    end,
    back = "parlor",
    places = {
        { id = "lid", label = "Lid", rect = { 334, 108, 612, 198 }, shape = "box",
          on_click = function()
              if L.box_playing() then return say("Wide open. The cylinder's turning.") end
              say("No keyhole, no catch. It opens itself, or not at all.")
          end },
        { id = "cylinder", label = "Cylinder", rect = { 370, 324, 540, 198 }, shape = "machine",
          when = function() return L.box_playing() end,
          on_click = function() say("Rows of pins. I should record this. Camera.") end,
          use = { camera = function() L.record_box() end },
          on_item = function(item) if item == "phone" then L.call() return true end return false end },
    },
})

-- ── the archive ─────────────────────────────────────────────────────────────
L.scene("archive", {
    title = "The Archive",
    description = "A narrow room of shelves and archive boxes, smelling of paper. Beatrice's desk holds a lamp, a photograph album and a fat ledger. A small green safe squats under the window.",
    color = "sand",
    back = "landing",
    places = {
        { id = "beatrice", label = "Beatrice", rect = { 100, 252, 120, 342 }, shape = "person", color = "rose",
          when = function() return daytime() end,
          on_click = function()
              if L.is("day2") then return neo.talk("beatrice_day2", F.met_b2 and "menu" or "hello") end
              neo.talk("beatrice_day3", F.met_b3 and "menu" or "hello")
          end },
        { id = "album", label = "Photograph album", rect = { 280, 468, 260, 101 }, shape = "book",
          on_click = function()
              if F.d2_beatrice_album then
                  return say("Three gaps where the photos were: the study in 1912, the kitchen in 1912, the house in 1924. Take each to its place.")
              end
              say("Beatrice's album. I should ask before I touch it.")
          end },
        { id = "estate_box", label = "Box: Estate, 1939", rect = { 600, 342, 200, 126 }, shape = "box",
          on_click = function()
              say("Empty, except a slip: \"Copied. J.C.\"")
              F.k_julian_copied = true
          end },
        { id = "shelves", label = "Shelves", rect = { 840, 162, 380, 234 }, shape = "shelf",
          look = "Ledgers, toy catalogs, a century of letters. Larkmoor kept everything. Almost everything." },
        { id = "safe", label = "Green safe", rect = { 1000, 450, 180, 144 }, shape = "safe",
          on_click = function()
              if F.d3_notebook_seen then return L.read("doc_notebook") end
              say("Locked. Beatrice's, I'd guess.")
          end },
    },
})

-- ── the kitchen and the dumbwaiter hatch ────────────────────────────────────
L.scene("kitchen", {
    title = "The Old Kitchen",
    description = function()
        local d = neo.text("A flagstone kitchen with a black iron range and a huge painted dresser loaded with plates. On the worktable sits a brass kitchen scale with a box of weights.")
        if L.is("night3") then return d .. " " .. neo.text("The kettle's cold; Gus is out on his rounds.") end
        if F.dresser_moved then d = d .. " " .. neo.text("The dresser stands aside, and a square hatch shows in the wall.") end
        return d .. " " .. neo.text("Gus keeps a kettle going in the corner.")
    end,
    color = function() return L.night() and "night" or "stone" end,
    back = "lobby",
    places = {
        { id = "gus", label = "Gus", rect = { 100, 270, 120, 324 }, shape = "person", color = "green",
          when = function() return daytime() end,
          on_click = function() neo.talk(L.is("day2") and "gus_day2" or "gus_day3") end },
        { id = "range", label = "Iron range", rect = { 260, 270, 260, 306 }, shape = "machine", color = "ink",
          look = "A black iron range, big enough to cook for thirty." },
        { id = "scale", label = "Scale and weights", rect = { 560, 450, 180, 108 }, shape = "table",
          look = "A brass kitchen scale and its box: weights of 1, 2, 4 and 8 pounds." },
        { id = "dresser", label = "Painted dresser", rect = { 780, 162, 380, 432 }, shape = "cabinet",
          when = function() return not F.dresser_moved end,
          look = "Painted with roses, loaded with plates. Gus says it's older than he is." },
        { id = "hatch", label = "Dumbwaiter hatch", rect = { 860, 288, 200, 180 }, shape = "panel",
          when = function() return F.dresser_moved end, go = "kitchen_hatch" },
        { id = "camera_spot_b", label = "Where the old camera stood", rect = { 520, 601, 320, 51 }, shape = "item",
          color = "gold",
          when = function() return neo.has("oldphoto_kitchen") and not F.photoB_done end,
          on_click = function() L.camera_spot("B") end },
    },
})

L.scene("kitchen_hatch", {
    title = "The Dumbwaiter",
    description = function()
        local d = neo.text("Behind the dresser a square hatch opens on a dark shaft. Ropes run up into the dark. Beside it: a crank with UP and DOWN arrows, a dial with three marks (KITCHEN, PANTRY, ATTIC), and a counterweight box with a plate: WEIGH YOUR LOAD AND MATCH IT HERE.")
        if L.car_here() then d = d .. " " .. neo.text("A wooden car the size of a tea chest sits in the shaft.") end
        return d
    end,
    color = "ink",
    back = "kitchen",
    places = {
        { id = "car", label = "Dumbwaiter car", rect = { 400, 270, 340, 270 }, shape = "box", color = "wood",
          when = function() return L.car_here() end,
          on_click = function()
              if not F.car_note_read then
                  say("A note. In the same hand as the card.")
                  L.mark("car_note_read")
                  return L.read("doc_car_note")
              end
              if F.clerk_in_car then return say("The Clerk sits in the car, hands folded.") end
              say("An empty car. Room for a passenger about the size of a clerk.")
          end,
          use = { clerk = function() L.load_clerk() end },
          on_item = function(item) if item == "phone" then L.call() return true end return false end },
        { id = "shaft", label = "Shaft", rect = { 400, 270, 340, 270 }, shape = "panel", color = "ink",
          when = function() return not L.car_here() end,
          look = "A shaft and ropes. The car's somewhere above." },
        { id = "controls", label = "Crank, dial and counterweight", rect = { 800, 216, 380, 342 }, shape = "machine",
          on_click = function() L.dumbwaiter() end },
    },
})

-- ── the lawn ────────────────────────────────────────────────────────────────
L.scene("garden", {
    title = "The Lawn",
    description = "Wet grass runs down to a low wall and the moor beyond. From here the whole house shows: three floors of gray stone, and high in the gable a small window behind shutters and ivy.",
    color = "sage",
    back = "lobby",
    places = {
        { id = "gable", label = "House gable", rect = { 500, 162, 280, 198 }, shape = "window", color = "stone",
          look = "A small window, high up in the gable. Shuttered, and the ivy's had it for years." },
        { id = "shed", label = "Gus's shed", rect = { 960, 360, 220, 198 }, shape = "box", color = "wood",
          look = "Gus's shed. Rakes, a wheelbarrow, and a radio playing to nobody." },
        { id = "camera_spot_c", label = "Where the old camera stood", rect = { 480, 594, 320, 50 }, shape = "item",
          color = "gold",
          when = function() return neo.has("oldphoto_lawn") and not F.photoC_done end,
          on_click = function() L.camera_spot("C") end },
    },
})

-- ── the service passage ─────────────────────────────────────────────────────
L.scene("passage", {
    title = "The Service Passage",
    description = "A slot of a corridor between the walls, barely wider than Margo's shoulders. Dust lies thick on the boards except where a line of fresh boot prints runs through it. Halfway along, a big iron winch is bolted to the wall beside a shaft of ropes.",
    color = "ink",
    back = "study",
    on_enter = function()
        if not F.passage_seen then
            F.passage_seen = true
            say("Fresh boot prints in a hundred years of dust. Big ones.")
        end
    end,
    places = {
        { id = "bootprints", label = "Boot prints", rect = { 120, 540, 440, 90 }, shape = "panel", color = "stone",
          on_click = function() say("Big boots. Recent. Somebody comes this way a lot.") end,
          use = { camera = function()
              if F.n2_bootprints_photo then return say("Got them already.") end
              neo.sound("sounds/camera.wav")
              say("Evidence. Size eleven, maybe.")
              L.mark("n2_bootprints_photo")
          end } },
        { id = "winch", label = "Iron winch", rect = { 600, 198, 320, 306 }, shape = "machine",
          on_click = function() L.music_lock() end },
        { id = "far_end", label = "Far end", rect = { 1080, 180, 140, 414 }, shape = "door", color = "ink",
          on_click = function()
              neo.sound("sounds/door-far.wav")
              neo.say("narrator", "[Somewhere ahead, a door closes softly.]")
              say("Locked from the other side. Whoever it was is gone.")
          end },
    },
})

-- ── the serving pantry ──────────────────────────────────────────────────────
L.scene("pantry", {
    title = "The Serving Pantry",
    description = function()
        if F.ladder_down then
            return "Shelves of old tins and a narrow upper hatch for the dumbwaiter. The trapdoor hangs open. A folding wooden ladder has dropped to the floor, and warm dust drifts down."
        end
        return "Shelves of old tins and a narrow upper hatch for the dumbwaiter, its ropes humming faintly. In the ceiling, a square trapdoor is painted over so many times it's nearly invisible."
    end,
    color = function() return L.night() and "night" or "wood" end,
    back = "landing",
    places = {
        { id = "hatch", label = "Dumbwaiter hatch", rect = { 120, 270, 220, 180 }, shape = "panel",
          on_click = function()
              if (V.car_level or 2) == 1 then return say("The car's here, at the pantry hatch.") end
              say("A shaft and ropes. No car at this floor.")
          end },
        { id = "trapdoor", label = "Trapdoor", rect = { 540, 162, 220, 72 }, shape = "panel", color = "cream",
          when = function() return not F.ladder_down end,
          look = "Painted shut, it looks like. There's no handle on this side." },
        { id = "ladder", label = "Ladder up", rect = { 560, 180, 180, 432 }, shape = "stairs",
          when = function() return F.ladder_down end, go = "workshop" },
        { id = "shelves", label = "Shelves of tins", rect = { 880, 180, 320, 378 }, shape = "shelf",
          look = "Tins of mustard powder older than my grandpa." },
    },
})
