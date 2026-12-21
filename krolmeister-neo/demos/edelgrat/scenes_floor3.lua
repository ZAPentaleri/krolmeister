-- Part of the Krolmeister Project (2019-2026). MIT license.
-- The Sealed Floor: the founder's floor, its sealed door, and the roof. The door, the sitting
-- room, the timeline wall and the roof are pictures; the rest are sketch scenes.

local A = E.act
local F = neo.flag

local function night() return F.a2_night and not F.a2_night_done end

-- Whether the floor's door opens from the landing just now.
local function floor_open()
    if not F.a2_door_open then return false end
    if A() == 2 then return not F.a2_closed end
    return A() == 3 and F.a3_paula_trust
end

-- ── landing3: the sealed door (picture) ─────────────────────────────────────
E.scene("landing3", {
    title = "The sealed door",
    picture = "pictures/landing3.png",
    places = {
        { id = "scratches", rect = { 755, 475, 0, 0 }, picture = "pictures/landing3_scratches.png",
          when = function() return F.a1_scratches end },
        { id = "tiles", label = "Tile panel", rect = { 470, 300, 340, 120 },
          on_click = function()
              if F.a2_door_open then
                  E.thinks("Her marks, the way up the Grat. Open now.")
              elseif F.a1_midnight then
                  E.door_puzzle()
              elseif F.a1_scratches then
                  E.thinks("Paula says midnight. I'll wait.")
              else
                  E.thinks("Six brass tiles, each engraved with a mark.")
              end
          end },
        { id = "door", label = "The oak door", rect = { 440, 80, 400, 210 },
          on_click = function()
              if floor_open() then
                  neo.go("f3_hall")
              elseif night() then
                  E.thinks("Locked. And Paula's office is locked. The outer stair, then. The roof hatch.")
              elseif A() == 3 then
                  E.thinks("Locked. Paula has the key.")
              elseif A() == 2 then
                  E.thinks("Locked. Paula took the key down to her office.")
              else
                  E.thinks("Fifty years shut. A wax seal across the gap.")
              end
          end },
        { id = "handle", label = "Handle", rect = { 740, 400, 90, 100 },
          on_click = function()
              if floor_open() then neo.go("f3_hall")
              elseif F.a1_midnight and not F.a2_door_open then E.door_puzzle()
              else E.thinks("The handle won't turn.") end
          end },
        { id = "seal", label = "Wax seal", rect = { 770, 490, 60, 60 },
          look = function()
              if F.a2_door_open then return "The seal, broken at last." end
              if F.a1_scratches then return "Scratches round the keyhole. Someone tried with a pin." end
              return "A wax seal with the hotel's crest: a bell over crossed keys."
          end },
        { id = "down", label = "Stair down", rect = { 60, 600, 300, 120 }, go = "stair" },
    },
})

-- ── the timed walk (puzzle P6, part 4): library, lobby, lodge, stair, landing3 ──
local ROUTE = { "library", "lobby", "lodge", "stair", "landing3" }
E.after_enter[#E.after_enter + 1] = function(scene)
    if not F.a3_timing_started or F.a3_timed then return end
    local at = neo.var.route_at or 1
    if ROUTE[at + 1] == scene then
        neo.var.route_at = at + 1
        if scene == "landing3" then
            F.a3_timed = true
            neo.say("player", "Six minutes. In the dark, about the same. Five back down, and five to hide it.")
            E.journal(18)
        end
    elseif ROUTE[at] ~= scene then
        F.a3_timing_started = false
        E.thinks("That's not the way he'd have come. I'll start again from the card table.")
    end
end

-- ── f3_hall: the founder's hall ─────────────────────────────────────────────
E.scene("f3_hall", {
    title = "The founder's hall",
    color = "#6B5A48",
    description = "A low hall under the beams, smelling of cold wood and old paper. Fifty years of dust lie on a runner. Four doors: sitting room, study, bedroom, and a narrow one marked with a red lamp. A framed letter hangs facing the door.",
    places = {
        { id = "letter", label = "Framed letter", rect = { 560, 150, 160, 180 }, shape = "note",
          on_click = function() E.read("doc_founder_letter") end },
        { id = "sitting", label = "Sitting room", rect = { 80, 170, 140, 330 }, shape = "door", go = "f3_sitting" },
        { id = "study", label = "Study", rect = { 300, 170, 140, 330 }, shape = "door", go = "f3_study" },
        { id = "bedroom", label = "Bedroom", rect = { 840, 170, 140, 330 }, shape = "door", go = "f3_bedroom" },
        { id = "darkroom", label = "Red-lamp door", rect = { 1060, 170, 120, 330 }, shape = "door", color = "brick", go = "f3_darkroom" },
        { id = "latch", label = "The sealed door (latch)", rect = { 480, 600, 320, 110 }, shape = "exit",
          on_click = function()
              if F.a2_roof_done and not F.a2_night_done then
                  if neo.has("pearl_earring") and F.a2_card_torn then
                      E.thinks("Bed. Then everything, in the morning.")
                      E.night_done()
                  else
                      E.thinks("Not yet. I want to see what they were after.")
                  end
              else
                  neo.go("landing3")
              end
          end },
    },
})

-- ── f3_sitting: the sitting room (picture) ──────────────────────────────────
local function smoke_level()
    if not F.a3_papers_burned or F.a3_rescued then return 0 end
    if F.a3_window_open then return 1 end
    return math.min(3, 1 + math.floor(E.smoke_seconds() / 30))
end
local function tube_ring(which)
    return function()
        if F.a3_papers_burned and not F.a3_rescued then
            if not F.a3_window_open then
                E.thinks("I can't get the breath to whistle. Air first.")
            elseif which == "left" then
                E.rescue()
            else
                E.thinks("Nobody. Wrong tube.")
            end
        elseif which == "left" then
            E.tube("paula", "Lodge. Who's there?")
            E.thinks("Just testing. Sorry, Paula.")
        elseif which == "middle" then
            E.thinks("No answer. The kitchen's tube.")
        else
            E.thinks("Nobody.")
        end
    end
end
E.scene("f3_sitting", {
    title = "The sitting room",
    picture = function() return F.a2_hatch_found and "pictures/f3_sitting_moved.png" or "pictures/f3_sitting.png" end,
    places = {
        { id = "glow", rect = { 0, 0, 0, 0 }, picture = "pictures/sit_evening.png",
          when = function() return F.a3_reenact_done end },
        { id = "open_window", rect = { 860, 120, 0, 0 }, picture = "pictures/sit_window_open.png",
          when = function() return F.a3_window_open end },
        { id = "seat", label = "Window seat", rect = { 820, 380, 380, 140 },
          on_click = function()
              if F.a3_seat_opened then
                  E.thinks("Empty now. Her guard post.")
              elseif A() == 3 then
                  E.thinks("Locked. Somebody has the key.")
              else
                  E.thinks("Cushions worn into the shape of one person. A tiny brass keyhole in the lid.")
              end
          end,
          photo = function()
              if A() == 3 and F.doc_photos and not F.a3_seat_compared then
                  E.photo("a3_seat_compared", "Then and now: the window seat.", "photos/linen_1926.png",
                      "Her 06:10 photograph of 10 January 1926 over the seat today: in 1926 the lid board sits a finger high.")
                  E.thinks("06:10, 10 January 1926. The seat's board sits a finger high. Somebody had it up in the night.")
                  E.journal(19)
              elseif F.a3_seat_compared then
                  E.thinks("I have that comparison.")
              else
                  E.thinks("Cushions worn into the shape of one person. Nothing to compare it with yet.")
              end
          end,
          use = { seat_key = function()
              if F.a3_reenact_done then E.climax() else E.thinks("Not yet. She said: read everything first.") end
          end } },
        { id = "window", label = "Window", rect = { 860, 120, 300, 228 },
          on_click = function()
              if F.a3_window_open then
                  E.thinks("Snow and air. Lovely air.")
              elseif F.a3_papers_burned and not F.a3_rescued then
                  if neo.var.sash_lifted then
                      F.a3_window_open = true
                      E.smoke_stop()
                      neo.say("player", "(gasps) Air.")
                  else
                      neo.say("player", "It won't budge!")
                  end
              else
                  E.thinks("Frosted shut.")
              end
          end },
        { id = "sash", label = "Sash handle", rect = { 950, 346, 120, 30 },
          on_click = function()
              if F.a3_papers_burned and not F.a3_window_open then
                  neo.var.sash_lifted = true
                  E.thinks("Lift... the sash gives a finger's width.")
              else
                  E.thinks("The sash handle. \"Lift, then push.\"")
              end
          end },
        { id = "stove", label = "Tile stove", rect = { 80, 200, 220, 420 },
          look = function()
              if F.a3_papers_burned and not F.a3_rescued then return "The damper's shut and too hot to touch." end
              if F.a3_reenact_done then return "Paula's lit it for the evening tour. Warm green tiles." end
              return "A green tile stove, cold for fifty years."
          end },
        { id = "cupboard_in", label = "Painted cupboard", rect = { 360, 160, 200, 440 },
          when = function() return not F.a2_hatch_found end, look = "Painted with gentians. Heavy." },
        { id = "cupboard_out", label = "Painted cupboard", rect = { 240, 160, 200, 440 },
          when = function() return F.a2_hatch_found end, look = "Dragged a foot from the wall. Gentians, and fresh scrape marks." },
        { id = "hatch", label = "Plastered hatch", rect = { 470, 260, 140, 140 },
          when = function() return F.a2_hatch_found end,
          look = "A square of plaster, a hatch's size. The dumbwaiter's top stop, sealed by her." },
        { id = "tube_left", label = "Speaking tube (left)", rect = { 4, 306, 52, 48 },
          on_click = function() E.whistle("left", tube_ring("left")) end },
        { id = "tube_middle", label = "Speaking tube (middle)", rect = { 4, 366, 52, 48 },
          on_click = function() E.whistle("middle", tube_ring("middle")) end },
        { id = "tube_right", label = "Speaking tube (right)", rect = { 4, 426, 52, 48 },
          on_click = function() E.whistle("right", tube_ring("right")) end },
        { id = "smoke1", rect = { 0, 0, 0, 0 }, picture = "pictures/smoke1.png", when = function() return smoke_level() == 1 end },
        { id = "smoke2", rect = { 0, 0, 0, 0 }, picture = "pictures/smoke2.png", when = function() return smoke_level() == 2 end },
        { id = "smoke3", rect = { 0, 0, 0, 0 }, picture = "pictures/smoke3.png", when = function() return smoke_level() == 3 end },
        { id = "back", label = "To the hall", rect = { 560, 640, 300, 80 },
          on_click = function()
              if F.a3_papers_burned and not F.a3_rescued then
                  E.thinks("Locked from outside. She turned the key.")
              else
                  neo.go("f3_hall")
              end
          end },
    },
    on_enter = function()
        if neo.has("seat_key") and not F.a3_seat_opened then neo.checkpoint("seat") end
    end,
})

-- ── f3_study: the study ─────────────────────────────────────────────────────
E.scene("f3_study", {
    title = "The study",
    color = "#4E5A4A",
    description = "A study lined with box files labeled by year. A big desk faces a wall pinned with cards, photographs and red thread, a timeline as long as the room. In the corner stands a narrow cupboard with a brass panel of four tiles.",
    places = {
        { id = "timeline", label = "Timeline wall", rect = { 60, 150, 460, 300 }, shape = "painting", color = "sand", zoom = "timeline" },
        { id = "register", label = "Desk: the 1925 register", rect = { 560, 400, 200, 100 }, shape = "book", color = "brick",
          on_click = function() E.read("doc_register") end },
        { id = "letters", label = "Desk: a bundle of letters", rect = { 780, 400, 180, 100 }, shape = "letter",
          on_click = function() E.read("doc_letters") end },
        { id = "desk", label = "Desk", rect = { 540, 500, 440, 100 }, shape = "desk",
          look = "Her desk. Everything squared to the edges." },
        { id = "archive", label = "Archive cupboard", rect = { 1040, 140, 180, 400 }, shape = "cabinet", color = "brass",
          when = function() return not F.a2_archive_open end,
          on_click = function()
              neo.tasks.add("t6", "Open the archive cupboard.")
              E.archive_puzzle()
          end },
        { id = "photos", label = "Archive: photographs", rect = { 1040, 140, 180, 120 }, shape = "photo",
          when = function() return F.a2_archive_open end, on_click = function() E.read("doc_photos") end },
        { id = "adoption", label = "Archive: a note", rect = { 1040, 280, 180, 120 }, shape = "note",
          when = function() return F.a2_archive_open end, on_click = function() E.read("doc_adoption") end },
        { id = "button", label = "Archive: a brass button", rect = { 1080, 420, 100, 100 }, shape = "item", color = "brass",
          when = function() return F.a2_archive_open end, take = "button_maren",
          look = "A bellboy's brass button, worn smooth. One of a pair, I'd bet." },
        { id = "anselm", label = "Dr. Vogt", rect = { 300, 300, 110, 260 }, shape = "person", color = "silver",
          when = function() return A() == 2 and not F.a2_closed end, on_click = function() E.talk_anselm() end },
        { id = "back", label = "To the hall", rect = { 520, 620, 240, 100 }, shape = "exit", go = "f3_hall" },
    },
})

-- ── timeline: the timeline wall (picture; the re-enactment board) ───────────
E.scene("timeline", {
    title = "The timeline wall",
    picture = "pictures/timeline.png",
    places = {
        { id = "gap", rect = { 232, 90, 0, 0 }, picture = "pictures/timeline_gap.png", when = function() return F.a2_card_torn end },
        { id = "cards", label = "Cards, 21:00 to 06:00", rect = { 20, 70, 1020, 600 },
          look = function()
              if F.a2_card_torn then return "Her night, card by card. The 23:00 cards are gone; a torn corner on a pin." end
              return "Her night, card by card, 9 to 10 January 1926, threaded to photographs. The register's margins, laid out."
          end },
        { id = "after", label = "AFTER column", rect = { 1060, 20, 200, 680 }, on_click = function() E.read("doc_after") end },
        { id = "board", label = "Re-enact the night", rect = { 380, 640, 520, 70 }, shape = "panel", color = "red", draw = true,
          when = function() return F.a3_reenact_started and not F.a3_reenact_done end,
          on_click = function() E.board_puzzle() end },
    },
    on_enter = function()
        if F.a2_roof_done and not F.a2_card_torn then
            F.a2_card_torn = true
            E.thinks("The 23:00 card's been torn off. Whatever happened at eleven, someone doesn't want it read.")
            E.journal(13)
        end
    end,
})

-- ── f3_bedroom: the bedroom ─────────────────────────────────────────────────
E.scene("f3_bedroom", {
    title = "The bedroom",
    color = "#5A4E62",
    description = "A narrow bed made up tight, a washstand, a small window. On the wall, a row of photographs of one girl growing up in front of a clockmaker's shop. A floor plan of the hotel is pinned by the door, with notes in a neat hand.",
    places = {
        { id = "girl", label = "Photographs of a girl", rect = { 380, 150, 420, 160 }, shape = "picture",
          on_click = function()
              E.thinks("The same girl, year by year, outside a shop: ROTH, CLOCKS, KESSELBRUNN.")
              if not F.a2_ida_photos then
                  F.a2_ida_photos = true
                  if F.doc_adoption then E.journal(12) end
              end
          end },
        { id = "plan", label = "Floor plan", rect = { 80, 200, 200, 240 }, shape = "note", on_click = function() E.read("doc_tube_plan") end },
        { id = "window", label = "Small window", rect = { 960, 140, 200, 220 }, shape = "window", color = "night",
          on_click = function()
              F.a1_window_rule = true
              E.thinks("A note on the frame: \"Lift, then push. Fifty winters taught me.\"")
          end },
        { id = "bed", label = "Bed", rect = { 300, 400, 480, 180 }, shape = "bed", look = "Made up tight, fifty years ago." },
        { id = "back", label = "To the hall", rect = { 860, 620, 240, 100 }, shape = "exit", go = "f3_hall" },
    },
})

-- ── f3_darkroom: the darkroom ───────────────────────────────────────────────
E.scene("f3_darkroom", {
    title = "The darkroom",
    color = "#3A1E1E",
    description = "A former maid's room painted black, with a red lamp, trays, a light box, and shelves of glass plates in wooden boxes. A ladder climbs to a roof hatch with an iron wheel.",
    places = {
        { id = "plates", label = "Plate box: \"If my words burn\"", rect = { 120, 200, 260, 160 }, shape = "box", color = "wood",
          on_click = function()
              if F.a3_papers_burned then
                  neo.var.plates_out = true
                  E.thinks("Glass plates. Every page she ever wanted read. To the light box with them.")
              else
                  E.thinks("Her handwriting: \"If my words burn.\" I'll leave it until they do.")
              end
          end },
        { id = "lightbox", label = "Light box", rect = { 480, 360, 300, 160 }, shape = "panel", color = "white",
          on_click = function()
              if neo.var.plates_out then
                  E.thinks("The margin page. Her statement. And Aurelius's April letter, on his own letterhead.")
                  E.thinks("A star over a wave. Celeste's ring.")
                  if not F.a3_plates_read then
                      F.a3_plates_read = true
                      E.journal(21)
                  end
                  E.read("doc_plates")
              else
                  E.thinks("A light box for reading negatives. Nothing on it.")
              end
          end },
        { id = "hatch", label = "Roof hatch", rect = { 900, 120, 220, 140 }, shape = "panel", color = "steel",
          look = "The roof hatch, wheel turned tight. Not in this wind." },
        { id = "lamp", label = "Red lamp", rect = { 640, 140, 80, 120 }, shape = "lamp", color = "red", look = "Her red safelight. It still works." },
        { id = "back", label = "To the hall", rect = { 520, 620, 240, 100 }, shape = "exit", go = "f3_hall" },
    },
})

-- ── roof: the roof route (picture; puzzle P4) ───────────────────────────────
E.scene("roof", {
    title = "The roof",
    picture = "pictures/roof.png",
    outdoor = true,
    places = {
        { id = "cross", label = "Start across the roof", rect = { 120, 560, 80, 80 },
          on_click = function() E.roof_puzzle() end },
        { id = "down", label = "Back down the outer stair", rect = { 60, 640, 120, 80 }, go = "terrace" },
    },
    on_enter = function()
        neo.checkpoint("roof")
        E.thinks("Her marks, on the chimneys. Read them first, Margo. Then move.")
        E.roof_puzzle()
    end,
})
