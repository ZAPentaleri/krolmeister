-- Part of the Krolmeister Project (2019-2026). MIT license.
-- The Inventor's Study: the escape room on Monday, and the same room on the days and nights after. One picture per
-- light (Act 1 lamplight, day, night) and per bookcase (shut, or swung open on the passage); the Clerk stands in his
-- corner by day and mid-floor at night, drawn over the night pictures.

local F, V = neo.flag, neo.var

local function act1() return L.is("act1") end
local function say(t) neo.say("player", t) end

L.scene("study", {
    title = "The Inventor's Study",
    back = false,
    picture = function()
        if act1() then return "pictures/study-act1.png" end
        return "pictures/study-" .. (L.night() and "night" or "day") .. (F.passage_open and "-open" or "") .. ".png"
    end,
    description = "A paneled study crowded with wonders: a desk with a tin elephant, a songbird in a gilt cage, a glass cabinet, a shelf of old toys and, in the corner, a life-sized clockwork clerk at a standing desk. A brass intercom horn hangs by the door. To the right of the fireplace a tall bookcase is topped by a carved owl.",
    color = "wood",
    on_enter = function()
        local p = L.part()
        if p == "act1" and not F.room_started then
            L.start_room()
        elseif p == "night1" and not F.n1_clerk_moved then
            say("The Clerk's moved. He was in the corner. Now he's facing the bookcase, and his back is open.")
            L.mark("n1_clerk_moved")
        elseif p == "night2" and not F.n2_study_seen then
            F.n2_study_seen = true
            say("The Clerk again. And the bookcase owl, just like the photo.")
        elseif p == "night3" and not F.race_started then
            neo.talk("gus_night3")
        end
    end,
    places = {
        { id = "poster", label = "Parade poster", rect = { 260, 86, 200, 198 }, shape = "painting", go = "poster" },
        { id = "desk", label = "Desk with elephant", rect = { 176, 418, 304, 176 }, shape = "desk",
          on_click = function()
              if not act1() then return say("Toby has reset the elephant for the next group.") end
              if F.a1_drawer_open then neo.go("desk_open") else L.elephant_lock() end
          end },
        { id = "songbird", label = "Songbird cage", rect = { 940, 194, 112, 353 }, shape = "cabinet",
          on_click = function()
              if act1() then return neo.go("songbird") end
              say("The songbird, wound down again. Toby keeps the key now.")
          end },
        { id = "cabinet", label = "Glass cabinet", rect = { 1060, 144, 116, 378 }, shape = "cabinet",
          on_click = function()
              if act1() then return neo.go("cabinet") end
              say("The cabinet's locked again for the next group.")
          end },
        { id = "shelf", label = "Toy shelf", rect = { 784, 562, 360, 86 }, shape = "shelf",
          on_click = function()
              if act1() then return neo.go("shelf") end
              say("The toys are back out of order, ready for the next group.")
          end },
        { id = "door", label = "Door", rect = { 1188, 126, 92, 472 }, shape = "door",
          on_click = function()
              if act1() then return neo.go("exitdoor") end
              neo.go("lobby")
          end },
        { id = "intercom", label = "Intercom", rect = { 1188, 47, 88, 68 }, shape = "panel",
          on_click = function()
              if act1() then return neo.hint() end
              say("A brass horn. Toby only listens during sessions.")
          end },
        { id = "mantel_clock", label = "Mantel clock", rect = { 608, 248, 84, 54 }, shape = "clock",
          on_click = function()
              if act1() then
                  local left = neo.countdown.left()
                  if not left or neo.option("no_timers") then return say("The clock's display is dark. No hurry, then.") end
                  local s = math.ceil(left / 1000)
                  return say(neo.text("{time} left.", { time = string.format("%d:%02d", math.floor(s / 60), s % 60) }))
              end
              say("The countdown display is dark.")
          end },
        { id = "fireplace", label = "Fireplace", rect = { 580, 338, 184, 180 }, shape = "panel",
          look = "Swept clean. Julian doesn't trust players with fire." },
        { id = "odile", label = "Odile", rect = { 492, 284, 84, 310 }, shape = "person", color = "plum", draw = true,
          when = function() return act1() end, talk = "odile_room" },
        { id = "julian", label = "Julian", rect = { 492, 284, 84, 310 }, shape = "person", color = "silver", draw = true,
          when = function() return L.is("day2", "day3") end,
          on_click = function() neo.talk(L.is("day2") and "julian_day2" or "julian_day3") end },
        -- The Clerk: in his corner by day (in the picture), mid-floor at night (drawn over it).
        { id = "clerk", label = "The Clerk", rect = { 112, 162, 132, 385 }, shape = "person",
          when = function() return not L.night() end,
          on_click = function()
              if act1() then return say("A clockwork clerk at a standing desk. The sign says DO NOT TOUCH. Real, then.") end
              if L.is("day3") then return say("Back in his corner. Somebody puts him back every morning.") end
              say("A clockwork clerk at a standing desk. DO NOT TOUCH, says the sign.")
          end },
        { id = "clerk_night", label = "The Clerk", rect = { 606, 295, 112, 356 }, shape = "person",
          picture = "pictures/clerk-standing.png",
          when = function() return L.night() and not F.clerk_taken end,
          on_click = function()
              if L.is("night3") then
                  if F.clerk_tested then
                      F.clerk_taken = true
                      neo.give("clerk")
                      return say("Come on, then. Seven pounds of clerk.")
                  end
                  if neo.has("cam") or F.cam_fitted then return L.clerk_works() end
              end
              say("He's moved. His back panel is open, and there's a gap where a part should be.")
          end },
        { id = "owl", label = "Carved owl", rect = { 796, 61, 96, 65 }, shape = "picture",
          on_click = function()
              if act1() then return say("A carved owl. It's not part of the room, says the little sign.") end
              if F.passage_open then return say("The owl's head is turned. The bookcase stands open.") end
              if not F.k_owl_door then return say("Its head is carved in place, or seems to be.") end
              neo.sound("sounds/creak.wav")
              neo.say("narrator", "[The bookcase swings out an inch.]")
              say("The bookcase is a door.")
              L.mark("passage_open")
          end },
        { id = "bookcase", label = "Bookcase", rect = { 768, 130, 140, 414 }, shape = "bookcase",
          when = function() return not F.passage_open or act1() end,
          look = "Old ledgers and toy catalogs. The owl on top watches the room." },
        { id = "gap", label = "Gap behind the bookcase", rect = { 892, 130, 48, 417 }, shape = "door", color = "ink",
          when = function() return F.passage_open and not act1() end, go = "passage" },
        { id = "camera_spot_a", label = "Where the old camera stood", rect = { 600, 601, 300, 51 }, shape = "item",
          color = "gold", draw = true,
          when = function() return neo.has("oldphoto_study") and not F.photoA_done end,
          on_click = function() L.camera_spot("A") end },
        { id = "cam_floor", label = "Something brass", rect = { 472, 616, 80, 36 }, shape = "item", color = "brass", draw = true,
          when = function() return L.is("night3") and F.race_started and not F.cam_picked end,
          on_click = function()
              F.cam_picked = true
              neo.give("cam")
              say("The cam! He dropped it.")
          end },
    },
})
