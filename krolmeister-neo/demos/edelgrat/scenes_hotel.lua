-- Part of the Krolmeister Project (2019-2026). MIT license.
-- The Sealed Floor: the hotel below the founder's floor, and outside. Most are sketch scenes;
-- the lobby, the display case, the trail map, the bell board and the drive gear are pictures.

local A = E.act
local F = neo.flag

local function night() return F.a2_night and not F.a2_night_done end

-- ── then and now (puzzle P1): the camera at a 1925 photo's view spot ────────
E.COMPARE = {
    lobby = { old = "ph_old_lobby", cmp = "ph_cmp_lobby", pic = "photos/old_lobby.png", label = "the lobby",
        say = "From the stair foot, it lines up. In 1925 the bell board stood behind the front desk. Now it's in the lodge." },
    north = { old = "ph_old_north", cmp = "ph_cmp_north", pic = "photos/old_north.png", label = "the north face",
        say = "The north face, then and now. An iron outer stair, and red marks painted on the chimneys. Her marks." },
    dining = { old = "ph_old_dining", cmp = "ph_cmp_dining", pic = "photos/old_dining.png", label = "the dining room",
        say = "The dining room. In 1925 there was a serving hatch in the inner wall. Now there's a patch of newer paper." },
    smoking = { old = "ph_old_smoking", cmp = "ph_cmp_smoking", pic = "photos/old_smoking.png", label = "the smoking room",
        say = "The library was the smoking room. The speaking tube by the card table is still there." },
}
function E.compare(which)
    local c = E.COMPARE[which]
    if not F[c.old] then
        E.thinks("Nothing here matches an old photo yet.")
        return
    end
    if F[c.cmp] then
        E.thinks(c.say)
        return
    end
    E.photo(c.cmp, "Then and now: " .. c.label .. ".", c.pic, c.say)
    E.thinks(c.say)
    E.check()
end
E.derive(function()
    if not F.a1_p1_done and E.all("ph_cmp_lobby", "ph_cmp_north", "ph_cmp_dining", "ph_cmp_smoking") then
        F.a1_p1_done = true
        E.journal(5)
        neo.tasks.done("t3")
    end
end)

-- ── room14: Margo's room ────────────────────────────────────────────────────
E.scene("room14", {
    title = "Room 14",
    color = "wood",
    description = function()
        if A() == 0 then
            return "Room 14, near midnight. A narrow pine-paneled room under a sloping ceiling. A tall window rattles with snow; beyond it, the cable car station's roof and one swinging lamp. A brass speaking tube by the door; my bag open on the bed."
        end
        return "Room 14. A narrow pine-paneled room under a sloping ceiling. A tall window on the snow, a brass speaking tube by the door, my bag on the bed."
    end,
    places = {
        { id = "window", label = "Window", rect = { 470, 150, 340, 300 }, shape = "window", color = "night",
          on_click = function()
              if A() == 0 then
                  E.prologue_crash()
              elseif night() and not F.a2_roof_done then
                  E.thinks("A light on the top floor. It moves.")
              else
                  E.thinks("The car hangs at the station, still.")
              end
          end },
        { id = "tube", label = "Speaking tube", rect = { 930, 250, 70, 90 }, shape = "panel", color = "brass",
          look = "A speaking tube to the porter's lodge. The cap is painted shut." },
        { id = "bed", label = "Bed", rect = { 60, 440, 380, 200 }, shape = "bed",
          look = function()
              if A() == 0 then return "My bag's still open. I can't sleep anyway." end
              return "Made, more or less. Sleep can wait."
          end },
        { id = "door", label = "Door to the hall", rect = { 1080, 160, 150, 440 }, shape = "door",
          on_click = function()
              if A() == 0 then
                  E.thinks("Not at midnight. I'll explore in the morning.")
              else
                  neo.go("hall1")
              end
          end },
    },
})

-- ── hall1: the first-floor hall ─────────────────────────────────────────────
E.scene("hall1", {
    title = "First-floor hall",
    color = "brick",
    description = "A long hall with a worn red runner, rooms 11 to 15 on both sides. At one end the main stair curls down to the lobby and up to the second floor; at the other, a plain door says STAFF.",
    places = {
        { id = "room14", label = "Room 14", rect = { 300, 180, 120, 300 }, shape = "door", go = "room14" },
        { id = "room15", label = "Room 15 (Greta)", rect = { 480, 180, 120, 300 }, shape = "door",
          on_click = function()
              if (A() == 1 and not F.a1_evening) then
                  E.sfx("knock")
                  neo.talk("greta", F.greta_met and "menu" or "first")
              elseif A() == 3 then
                  E.thinks("No answer. She'll be down by the lobby fire.")
              else
                  E.thinks("No answer.")
              end
          end },
        { id = "room12", label = "Room 12 (Dr. Vogt)", rect = { 660, 180, 120, 300 }, shape = "door",
          on_click = function()
              E.sfx("knock")
              neo.say("anselm", "Busy! Come back with a better question.", { filter = "muffled" })
          end },
        { id = "stair_down", label = "Main stair down", poly = { 20, 640, 120, 470, 250, 470, 230, 640 }, color = "stone", go = "lobby" },
        { id = "stair_up", label = "Main stair up", poly = { 20, 300, 120, 150, 250, 150, 230, 300 }, color = "stone", go = "hall2" },
        { id = "staff", label = "STAFF door", rect = { 1060, 200, 140, 300 }, shape = "door", color = "stone", go = "stair" },
    },
})

-- ── lobby (picture) ─────────────────────────────────────────────────────────
local function paula_here() return (A() == 1 or A() == 3) end
local function greta_here() return (A() == 1 and F.a1_dinner_done) or A() == 3 end

E.scene("lobby", {
    title = "Lobby",
    picture = "pictures/lobby.png",
    places = {
        { id = "portrait", label = "The founder's portrait", rect = { 560, 90, 160, 210 },
          look = "Maren Halder, 1925. Twenty-three, rope over her shoulder, not smiling for anyone.",
          photo = function()
              E.photo("ph_portrait", "Maren Halder, 1925, the lobby portrait.", nil, "A young woman with a coiled rope over her shoulder, unsmiling.")
              E.thinks("For the show. She'd have hated it.")
          end },
        { id = "case", label = "Display case", rect = { 900, 330, 260, 200 }, zoom = "display" },
        { id = "desk", label = "Front desk", rect = { 470, 360, 340, 140 },
          on_click = function()
              if paula_here() then E.talk_paula() else E.thinks("Nobody at the desk. Paula's asleep.") end
          end },
        { id = "chair", label = "Fireplace chair", rect = { 80, 400, 180, 200 },
          on_click = function()
              if greta_here() then E.talk_greta_lobby() else E.thinks("A wing chair by the fire. Somebody's favorite.") end
          end },
        { id = "paula", label = "Paula", rect = { 486, 230, 64, 128 }, shape = "person", color = "rose", draw = true,
          when = paula_here, on_click = function() E.talk_paula() end },
        { id = "greta", label = "Greta", rect = { 150, 360, 64, 128 }, shape = "person", color = "cream", draw = true,
          when = greta_here, on_click = function() E.talk_greta_lobby() end },
        { id = "moser", label = "Sergeant Moser", rect = { 1020, 160, 64, 150 }, shape = "person", color = "teal", draw = true,
          when = function() return F.a3_car_arrives and not F.end_done end,
          on_click = function() E.final_board() end },
        { id = "bar", label = "Bar", rect = { 250, 280, 56, 220 }, go = "bar" },
        { id = "dining", label = "Dining room", rect = { 316, 280, 56, 220 }, go = "dining" },
        { id = "library", label = "Library", rect = { 382, 280, 56, 220 }, go = "library" },
        { id = "lodge", label = "Porter's lodge", rect = { 740, 230, 56, 130 }, go = "lodge" },
        { id = "office", label = "Office", rect = { 826, 280, 56, 220 },
          on_click = function()
              if night() then E.thinks("Locked. Paula's asleep.") else neo.go("office") end
          end },
        { id = "terrace", label = "Terrace doors", rect = { 1170, 170, 100, 330 }, go = "terrace" },
        { id = "stair", label = "Main stair", rect = { 0, 560, 300, 160 }, go = "hall1",
          photo = function() E.compare("lobby") end },
    },
})

-- ── display: the display case ───────────────────────────────────────────────
local OLD = {
    { id = "photo_a", key = "ph_old_lobby", rect = { 40, 40, 280, 190 }, pic = "photos/old_lobby.png", label = "Photo A: the lobby, 1925",
      alt = "The lobby from the stairs: the front desk, and behind it a tall board of little windows." },
    { id = "photo_b", key = "ph_old_north", rect = { 340, 40, 280, 190 }, pic = "photos/old_north.png", label = "Photo B: the north face, 1925",
      alt = "The hotel's north face from the terrace: an iron outer stair, and red marks on three chimneys." },
    { id = "photo_c", key = "ph_old_dining", rect = { 640, 40, 280, 190 }, pic = "photos/old_dining.png", label = "Photo C: the dining room, 1925",
      alt = "The dining room from the windows: a serving hatch in the inner wall." },
    { id = "photo_d", key = "ph_old_smoking", rect = { 960, 40, 280, 190 }, pic = "photos/old_smoking.png", label = "Photo D: the smoking room, 1925",
      alt = "The smoking room: a card table, and a brass speaking tube mouthpiece beside it." },
}
local display_places = {}
for _, o in ipairs(OLD) do
    display_places[#display_places + 1] = { id = o.id, label = o.label, rect = o.rect,
        look = function() return o.alt .. " I could photograph it." end,
        photo = function()
            if E.photo(o.key, o.label .. ".", o.pic, o.alt) then
                E.thinks("Got it. Now to find where it was taken from.")
            else
                E.thinks("I have that one.")
            end
        end }
end
local function notebook(page)
    return function()
        if not F.a1_notebook_open then
            E.thinks("Under glass. I can see the title: Routes, M.H. 1924.")
            return
        end
        E.read(page)
    end
end
display_places[#display_places + 1] = { id = "marks", label = "Notebook: My marks", rect = { 380, 300, 258, 340 }, on_click = notebook("doc_marks") }
display_places[#display_places + 1] = { id = "up_grat", label = "Notebook: Up the Grat", rect = { 642, 300, 258, 340 }, on_click = notebook("doc_up_grat") }
display_places[#display_places + 1] = { id = "tag", label = "Brass tag", rect = { 960, 530, 90, 60 }, look = "A brass key-ring tag: \"Lodge.\"" }
E.scene("display", { title = "The display case", picture = "pictures/display.png", places = display_places })

-- ── bar: the Gratstube ──────────────────────────────────────────────────────
E.scene("bar", {
    title = "The Gratstube",
    color = "wood",
    description = "A low, smoky-beamed room with a copper-topped bar and benches under small windows. A huge hand-painted trail map of the Edelgrat hangs over the fireplace, its paint crazed with age. Nobody is serving.",
    places = {
        { id = "map", label = "Trail map", rect = { 380, 140, 520, 280 }, shape = "painting", zoom = "trailmap" },
        { id = "counter", label = "Bar", rect = { 900, 360, 340, 200 }, shape = "counter", color = "orange",
          look = "Copper top, a century of elbows. Nobody's serving." },
        { id = "celeste", label = "Celeste Marlow", rect = { 120, 300, 110, 260 }, shape = "person", color = "plum",
          when = function() return A() == 1 end, on_click = function() E.talk_celeste() end },
        { id = "benches", label = "Benches", rect = { 60, 520, 400, 120 }, shape = "table",
          look = "Benches under the windows. The snow's halfway up the glass." },
        { id = "back", label = "To the lobby", rect = { 560, 600, 160, 110 }, shape = "exit", go = "lobby" },
    },
})

-- ── trailmap: the painted map (picture) ─────────────────────────────────────
local TRAIL = {
    { "church", 140, 560, "By the church. A bar: straight on." },
    { "sennalp", 320, 470, "Sennalp, by a little painted spring. A hook to the left." },
    { "boulder", 500, 400, "The split boulder. A hook to the right." },
    { "steps", 680, 300, "The Steps. Two bars: hands." },
    { "hut", 860, 220, "The hut. A dot: rest." },
    { "ridge", 1060, 130, "The ridge. A bar: straight on to the top." },
}
local trail_places = {
    { id = "map", label = "The trail map", rect = { 14, 14, 1252, 692 },
      look = "Her route up the Grat, painted on the bar's wall.",
      photo = function()
          if not F.doc_trailmap then
              F.doc_trailmap = true
              neo.documents.give("doc_trailmap")
              E.sfx("crank")
          end
          E.thinks("Got the whole map. Six marks, church to ridge.")
          E.check()
      end },
}
for _, m in ipairs(TRAIL) do
    trail_places[#trail_places + 1] = { id = m[1], label = m[4]:match("^[^.]+"), rect = { m[2] - 4, m[3] - 4, 56, 56 }, look = m[4],
        photo = trail_places[1].photo }
end
trail_places[#trail_places + 1] = { id = "signature", label = "Signature", rect = { 1050, 650, 140, 40 },
    look = "J.H. 1925. Josef Halder, her father. He painted this, not her.", photo = trail_places[1].photo }
E.scene("trailmap", { title = "The trail map", picture = "pictures/trailmap.png", places = trail_places })

-- ── lodge: the porter's lodge ───────────────────────────────────────────────
E.scene("lodge", {
    title = "Porter's lodge",
    color = "sand",
    description = "A cramped room behind the front desk, warm from a pipe. A tall glass-fronted bell board fills one wall; a rack of brass speaking tube mouthpieces with faded labels fills another. Sacks of de-icing salt are stacked by the door.",
    places = {
        { id = "bellboard", label = "Bell board", rect = { 60, 150, 360, 380 }, shape = "panel", color = "brick", zoom = "bellboard" },
        { id = "tube_floor3", label = "Tube: FLOOR 3", rect = { 500, 170, 90, 90 }, shape = "panel", color = "brass",
          on_click = function()
              E.whistle("lodge_floor3", function()
                  if night() then
                      E.tube("narrator", "(breathing)")
                      E.sfx("door", "The cap slams.")
                      E.thinks("Someone's up there. And they don't want to chat.")
                      F.a2_tube_heard = true
                  else
                      E.thinks("No answer.")
                  end
              end)
          end },
        { id = "tubes", label = "Other tubes", rect = { 620, 170, 220, 90 }, shape = "panel", color = "brass",
          on_click = function() E.whistle("lodge_rooms", function() E.thinks("No answer. Most of these rooms have new telephones.") end) end },
        { id = "hooks", label = "Key hooks", rect = { 880, 160, 200, 120 }, shape = "panel", color = "wood",
          look = function()
              if A() == 3 and not F.a3_key_hook_seen then return "Hooks for every door but the top floor. Paula keeps that one in her office." end
              return "Hooks for every door but the top floor."
          end },
        { id = "salt", label = "Salt sacks", rect = { 880, 420, 220, 160 }, shape = "mailbag",
          on_click = function()
              if F.a3_reenact_started and not neo.has("salt_sack") and not F.a3_cage_loaded then
                  neo.give("salt_sack")
                  E.thinks("One small sack. Heavy enough to fool a dumbwaiter's brake.")
              elseif neo.has("salt_sack") then
                  E.thinks("One's enough.")
              else
                  E.thinks("De-icing salt. Heavy.")
              end
          end },
        { id = "corridor", label = "Corridor to the service stair", rect = { 1140, 150, 120, 440 }, shape = "door", color = "stone", go = "stair" },
        { id = "back", label = "To the lobby", rect = { 500, 600, 260, 110 }, shape = "exit", go = "lobby" },
    },
})

-- ── bellboard: the bell board (picture) ─────────────────────────────────────
local BELLS = { "11", "12", "13", "14", "15", "21", "22", "23", "Smoking room", "Dining", "Library", "Floor 3", "Kitchen", "Terrace", "Lodge", "Office" }
local function bell_state(name)
    if name == "21" then
        if F.a3_red_flag_final or (F.a3_dw_sent and not F.a3_board_reset) then return "red" end
        if F.a3_white_rung and not F.a3_board_reset then return "white" end
    end
    if name == "Floor 3" and F.a2_night and not F.a3_board_reset then return "white" end
    return nil
end
local bell_places = {}
for i, name in ipairs(BELLS) do
    local x, y = 260 + ((i - 1) % 4) * 150, 120 + math.floor((i - 1) / 4) * 130
    bell_places[#bell_places + 1] = { id = "w_" .. name:lower():gsub(" ", "_"), rect = { x, y, 0, 0 },
        picture = function() return bell_state(name) == "red" and "pictures/bell_red.png" or "pictures/bell_white.png" end,
        when = function() return bell_state(name) ~= nil end }
    bell_places[#bell_places + 1] = { id = "bell_" .. name:lower():gsub(" ", "_"), label = name, rect = { x, y, 120, 100 },
        look = function()
            local s = bell_state(name)
            if s == "red" then return name .. ": the red arrow." end
            if s == "white" then return name .. ": a white card. Somebody rang." end
            if name == "Library" then return "Library: the name's painted over. It was the smoking room once." end
            return name .. ": blank."
        end }
end
bell_places[#bell_places + 1] = { id = "lever", label = "Reset lever", rect = { 1080, 280, 60, 200 },
    look = "The reset lever. It pulls every flag back. Better leave the board as it is." }
E.scene("bellboard", {
    title = "The bell board",
    picture = "pictures/bellboard.png",
    places = bell_places,
    on_enter = function()
        if F.a3_rescued and not F.a3_red_flag_final then
            F.a3_red_flag_final = true
            E.thinks("Paula reset every flag. And now there's a red arrow at 21 again.")
            E.thinks("Somebody's sent the dumbwaiter down from the suite. Down, not up.")
            E.journal(22)
        elseif F.a3_dw_sent and not F.a3_red_seen then
            F.a3_red_seen = true
            E.thinks("A red arrow at 21. \"The other flag.\" The dumbwaiter.")
            E.journal(17)
        end
    end,
})

-- ── office: Paula's office ──────────────────────────────────────────────────
E.scene("office", {
    title = "Paula's office",
    color = "sage",
    description = "A tidy office with a modern laptop on a 1925 desk. Framed newspaper pages about the centenary hang on the wall beside a key cabinet.",
    places = {
        { id = "will", label = "Will copy", rect = { 440, 330, 200, 110 }, shape = "note",
          on_click = function()
              if F.a1_will_live then E.read("doc_will") else E.thinks("Papers on Paula's desk. I'd better ask first.") end
          end },
        { id = "laptop", label = "Laptop", rect = { 700, 320, 180, 120 }, shape = "computer",
          look = "Spreadsheets. A great many red numbers. None of my business." },
        { id = "cabinet", label = "Key cabinet", rect = { 1000, 150, 180, 260 }, shape = "cabinet", color = "steel",
          on_click = function()
              if A() == 3 then
                  if not F.a3_key_hook_seen then
                      F.a3_key_hook_seen = true
                      E.thinks("The third floor's key is here, on the hook marked 2. Paula's so tidy. Someone else hung it.")
                  else
                      E.thinks("The top floor's key, on the wrong hook.")
                  end
              else
                  E.thinks("The hook for the third floor is empty: Paula keeps that key on her.")
              end
          end },
        { id = "papers", label = "Newspaper pages", rect = { 140, 140, 260, 200 }, shape = "picture",
          on_click = function() E.read("doc_clipping") end },
        { id = "back", label = "To the lobby", rect = { 520, 600, 240, 110 }, shape = "exit", go = "lobby" },
    },
})

-- ── dining: the dining room ─────────────────────────────────────────────────
E.scene("dining", {
    title = "Dining room",
    color = "cream",
    description = function()
        if A() == 1 and F.a1_evening and not F.a1_dinner_done then
            return "The dining room by lamplight, one long table laid for dinner. Everyone's here. Along the inner wall, a rectangle of newer wallpaper sits a little proud of the old."
        end
        return "A bright room of white tables and tall windows on the white-out. Along the inner wall, a rectangle of newer wallpaper sits a little proud of the old, about the size of a serving hatch."
    end,
    places = {
        { id = "patch", label = "Papered rectangle", rect = { 160, 200, 200, 150 }, shape = "panel", color = "paper",
          on_click = function()
              if F.a3_red_flag_final and not F.a3_necklace_found then
                  E.dining_hatch()
              elseif F.a3_necklace_found then
                  E.thinks("The hatch, torn open. The cage is empty now.")
              elseif F.ph_cmp_dining then
                  E.thinks("The hatch from the old photo. Papered over.")
              else
                  E.thinks("Newer wallpaper, a little proud of the old. Odd.")
              end
          end },
        { id = "table", label = "Dinner table", rect = { 440, 400, 420, 160 }, shape = "table",
          on_click = function()
              if A() == 1 and F.a1_evening and not F.a1_dinner_done then
                  neo.talk("dinner")
              else
                  E.thinks("White cloths, folded napkins. Very centenary.")
              end
          end },
        { id = "windows", label = "Tall windows", rect = { 960, 130, 260, 320 }, shape = "window",
          look = "White-out. The windows are where the 1925 photo was taken from.",
          photo = function() E.compare("dining") end },
        { id = "back", label = "To the lobby", rect = { 520, 600, 240, 110 }, shape = "exit", go = "lobby" },
    },
})

-- ── library: the old smoking room ───────────────────────────────────────────
E.scene("library", {
    title = "Library",
    color = "moss",
    description = "Leather chairs, a green-baize card table, shelves of guidebooks. Beside the card table, a brass speaking tube mouthpiece pokes from the paneling. Dr. Vogt's own book stands face-out on a stand.",
    places = {
        { id = "anselm", label = "Dr. Vogt", rect = { 120, 260, 110, 260 }, shape = "person", color = "silver",
          when = function() return A() == 1 end, on_click = function() E.talk_anselm() end },
        { id = "celeste", label = "Celeste", rect = { 1040, 280, 110, 260 }, shape = "person", color = "plum",
          when = function() return F.a3_celeste_library and not F.a3_reenact_done end,
          on_click = function() neo.say("celeste", "Not now, dear. I'm reading about your bellboy.") end },
        { id = "book", label = "Dr. Vogt's book", rect = { 300, 180, 120, 150 }, shape = "book", color = "red",
          on_click = function() E.read("doc_affair") end },
        { id = "card_table", label = "Card table", rect = { 480, 400, 320, 150 }, shape = "table", color = "green",
          on_click = function()
              if F.a3_reenact_started and not F.a3_timed then
                  F.a3_timing_started = true
                  neo.var.route_at = 1
                  neo.say("player", "Starting the clock. Twenty-three fifteen, Herr Wexham goes for his cigar case.")
              else
                  E.thinks("Green baize. Aurelius Wexham signed a chit here at eleven o'clock, 9 January 1926.")
              end
          end,
          photo = function() E.compare("smoking") end },
        { id = "tube", label = "Speaking tube", rect = { 840, 280, 60, 70 }, shape = "panel", color = "brass",
          look = "The smoking room tube. Where the telegram whistle came in." },
        { id = "shelves", label = "Guidebooks", rect = { 920, 140, 300, 120 }, shape = "bookcase",
          look = "Three shelves of Ashby's Byways. Grandpa would be thrilled." },
        { id = "back", label = "To the lobby", rect = { 520, 600, 240, 110 }, shape = "exit", go = "lobby" },
    },
})

-- ── hall2: the second-floor hall ────────────────────────────────────────────
E.scene("hall2", {
    title = "Second-floor hall",
    color = "plum",
    description = "A wider, grander hall with a brass number plate on a double door: 21, THE GIPFEL SUITE. Rooms 22 and 23 sit beside it. The STAFF door is at the far end.",
    places = {
        { id = "suite21", label = "Suite 21", rect = { 420, 160, 240, 340 }, shape = "door", color = "brick",
          on_click = function()
              if F.a3_reenact_started and F.a3_celeste_library and not F.a3_reenact_done then
                  neo.go("suite21")
              elseif F.a3_reenact_done then
                  E.thinks("Ms. Marlow's back from the library. Better not.")
              else
                  E.thinks("Locked. Ms. Marlow's suite.")
              end
          end },
        { id = "room22", label = "Room 22", rect = { 720, 200, 120, 280 }, shape = "door",
          look = "Next door to the suite. The wall between them is thick enough for a shaft." },
        { id = "room23", label = "Room 23", rect = { 880, 200, 120, 280 }, shape = "door", look = "Room 23. Empty this weekend." },
        { id = "staff", label = "STAFF door", rect = { 1080, 200, 140, 300 }, shape = "door", color = "stone", go = "stair" },
        { id = "stair_down", label = "Main stair down", poly = { 20, 640, 120, 470, 250, 470, 230, 640 }, color = "stone", go = "hall1" },
    },
})

-- ── suite21: the Gipfel Suite ───────────────────────────────────────────────
E.scene("suite21", {
    title = "The Gipfel Suite",
    color = "#5E7F64",
    description = "A sitting room in faded green silk with a marble fireplace and a tall gilt mirror on the inner wall. A white porcelain bell push sits by the door. The fireplace set hangs on its stand: shovel, brush, tongs, and an empty hook.",
    places = {
        { id = "fireplace_set", label = "Fireplace set", rect = { 140, 300, 160, 260 }, shape = "panel", color = "silver",
          look = "Shovel, brush, tongs. And an empty hook where the poker should hang.",
          photo = function()
              if E.photo("ph_poker_hook", "Suite 21's fireplace set: an empty hook.", nil, "Shovel, brush, tongs, and an empty hook, the same crest as the poker in the gear.") then
                  E.thinks("Shovel, brush, tongs. And an empty hook where the poker should hang. Same crest as the one in the gear.")
                  E.journal(16)
              else
                  E.thinks("I have that.")
              end
          end },
        { id = "bell", label = "Bell push", rect = { 1100, 300, 60, 60 }, shape = "panel", color = "white",
          on_click = function()
              E.sfx("bell_far", "A small bell rings somewhere below.")
              F.a3_white_rung = true
          end },
        { id = "mirror", label = "Gilt mirror", rect = { 520, 130, 240, 340 }, shape = "picture", color = "gold",
          when = function() return not F.a3_mirror_open end,
          on_click = function()
              F.a3_mirror_open = true
              E.thinks("The mirror's on hinges. It swings open: a serving hatch, and a little cage waiting in the dark.")
              E.thinks("An enamel plate: \"LOAD BEFORE RAISING.\"")
          end },
        { id = "cage", label = "Dumbwaiter cage", rect = { 540, 180, 200, 220 }, shape = "box", color = "ink",
          when = function() return F.a3_mirror_open end,
          look = function()
              if F.a3_cage_loaded and not F.a3_dw_sent then return "The salt sack sits in the cage." end
              if F.a3_dw_sent then return "The shaft's empty. The cage is upstairs." end
              return "A little cage on ropes. An enamel plate: \"LOAD BEFORE RAISING.\""
          end,
          use = { salt_sack = function()
              neo.take("salt_sack")
              F.a3_cage_loaded = true
              E.thinks("The sack in the cage. About the weight of a chamois bag and a very bad idea.")
          end } },
        { id = "up", label = "Cord: UP", rect = { 770, 180, 40, 220 }, shape = "panel", color = "red",
          when = function() return F.a3_mirror_open end,
          on_click = function()
              if F.a3_dw_sent then
                  E.thinks("It's gone up already.")
              elseif not F.a3_cage_loaded then
                  E.thinks("It won't go up empty. The brake needs weight.")
              else
                  F.a3_dw_sent = true
                  E.sfx("rumble", "A rumble climbs inside the wall.")
                  E.thinks("Up inside the wall. Past Room 22. Mrs. Albright's \"rats.\"")
              end
          end },
        { id = "down", label = "Cord: DOWN", rect = { 820, 180, 40, 220 }, shape = "panel", color = "blue",
          when = function() return F.a3_mirror_open end,
          look = "The DOWN cord. Not yet: I want to see where it stops." },
        { id = "back", label = "To the hall", rect = { 520, 600, 240, 110 }, shape = "exit", go = "hall2" },
    },
})

-- ── stair: the service stair ────────────────────────────────────────────────
local function dial_reads()
    if F.a3_red_flag_final then return "G" end
    if F.a3_dw_sent then return "3" end
    if F.a3_mirror_open then return "2" end
    return "G"
end
E.scene("stair", {
    title = "The service stair",
    color = "stone",
    description = function()
        local s = "A plain stone stair spiraling through all four floors, lit by bare bulbs. Beside it runs the laundry chute, with a small iron door on every landing. A round brass dial with an arrow reads G, 1, 2, 3."
        if night() then return s .. " The door to the outer stair stands open; its chain hangs loose." end
        return s .. " Another door, chained, leads out onto the iced outer stair."
    end,
    places = {
        { id = "chute", label = "Laundry chute door", rect = { 80, 260, 120, 120 }, shape = "box", color = "steel",
          on_click = function()
              F.a1_chute_seen = true
              E.thinks("A hand's width across. Towels go down it. Nobody climbs it.")
          end },
        { id = "dial", label = "Dumbwaiter dial", rect = { 260, 220, 110, 110 }, shape = "clock",
          on_click = function()
              local r = dial_reads()
              if r == "3" and not F.a3_dial_3 then
                  F.a3_dial_3 = true
                  E.thinks("The arrow says 3. The cage's top stop is the founder's floor.")
              elseif r == "G" and F.a3_red_flag_final then
                  E.thinks("G. Somebody's sent the cage all the way down.")
              else
                  E.thinks("The dial's arrow points at " .. r .. ".")
              end
          end },
        { id = "fuse", label = "Fuse box", rect = { 420, 240, 100, 120 }, shape = "panel",
          on_click = function()
              if night() and not F.a2_fuse_fixed then
                  F.a2_fuse_fixed = true
                  E.thinks("The fuse for floor 3 is pulled. Someone wanted the dark up there. Back in it goes.")
              else
                  E.thinks("Fuses, all in.")
              end
          end },
        { id = "outer", label = "Outer stair door", rect = { 580, 180, 130, 320 }, shape = "door", color = "sky",
          on_click = function()
              if night() and not F.a2_roof_done then
                  E.thinks("The chain's hanging loose. Out, then, and up.")
                  neo.go("roof")
              else
                  E.thinks("Chained. \"No guests on the roof in winter.\"")
              end
          end },
        { id = "ground", label = "Ground floor (lodge)", rect = { 760, 520, 140, 120 }, shape = "exit", go = "lodge" },
        { id = "first", label = "First floor", rect = { 940, 400, 140, 120 }, shape = "exit", go = "hall1" },
        { id = "second", label = "Second floor", rect = { 940, 250, 140, 120 }, shape = "exit", go = "hall2" },
        { id = "landing", label = "Up to the top landing", rect = { 1100, 120, 150, 140 }, shape = "stairs",
          on_click = function()
              if A() == 1 and not F.a1_scratches then
                  E.thinks("Staff only up there, Paula said. And it's sealed anyway.")
              else
                  neo.go("landing3")
              end
          end },
    },
})

-- ── terrace ─────────────────────────────────────────────────────────────────
E.scene("terrace", {
    title = "The terrace",
    color = "slate",
    outdoor = true,
    description = "A stone terrace heaped with snow, its railing lost in drifts. The cable car station squats at one end; at the hotel wall, an iron outer stair climbs past the windows to the roof, chained at the bottom.",
    places = {
        { id = "outer", label = "Outer stair", rect = { 120, 160, 140, 420 }, shape = "stairs", color = "steel",
          on_click = function()
              if night() and not F.a2_roof_done then
                  neo.go("roof")
              elseif F.a1_snow_slide then
                  if not F.a1_prints_seen then
                      F.a1_prints_seen = true
                      E.journal(6)
                      E.photo("ph_prints", "Small boot prints on the outer stair.", nil, "Small, narrow boot prints going up the iced iron steps.")
                  end
                  E.thinks("Small boot prints going up. Not Jonas's boots.")
              else
                  E.thinks("Iced iron, chained at the bottom. \"No guests on the roof in winter.\"")
              end
          end },
        { id = "north", label = "North face spot", rect = { 420, 380, 160, 120 }, shape = "sign",
          look = "From here you can see the whole north face. The 1925 photo was taken from about here.",
          photo = function() E.compare("north") end },
        { id = "station", label = "Path to the station", rect = { 960, 220, 260, 280 }, shape = "exit", color = "cream", go = "station" },
        { id = "back", label = "Into the lobby", rect = { 600, 600, 200, 110 }, shape = "exit", go = "lobby" },
    },
})

-- ── station: the top station ────────────────────────────────────────────────
local function jonas_here() return not (A() == 2) end
E.scene("station", {
    title = "Top station",
    color = "steel",
    outdoor = true,
    description = function()
        if F.a3_car_fixed then
            return "The top station. The red cabin's gone down; the cables hum. Behind a glass wall, the engine house: the great toothed wheel, the motor, a workbench, shelves of parts."
        end
        return "A concrete hall open to the storm on one side, where the red cabin hangs from its cables. Behind a glass wall, the engine house: a great toothed wheel, a motor, a workbench, shelves of parts."
    end,
    places = {
        { id = "jonas", label = "Jonas", rect = { 160, 260, 110, 280 }, shape = "person", color = "orange",
          when = jonas_here, on_click = function() E.talk_jonas() end,
          use = { spare_segment = function() E.give_segment() end } },
        { id = "gear", label = "Drive gear", rect = { 420, 180, 360, 300 }, shape = "machine", zoom = "gear" },
        { id = "shelf", label = "Parts shelf", rect = { 860, 180, 200, 300 }, shape = "shelf", zoom = "parts" },
        { id = "cabin", label = "Red cabin", rect = { 1080, 140, 160, 160 }, shape = "box", color = "red",
          when = function() return not F.a3_car_fixed end,
          look = "The red cabin, hanging still. Nobody up, nobody down." },
        { id = "back", label = "To the terrace", rect = { 520, 600, 240, 110 }, shape = "exit", go = "terrace" },
    },
})

E.scene("parts", {
    title = "Parts shelf",
    color = "wood",
    description = "Shelves of labeled parts. Three big ones on the bottom shelf: WHEEL SEG. A, WHEEL SEG. B, PINION.",
    places = {
        { id = "seg_a", label = "WHEEL SEG. A", rect = { 160, 320, 260, 160 }, shape = "crate", color = "red",
          look = "Red, and marked SCRAP. Not that." },
        { id = "seg_b", label = "WHEEL SEG. B", rect = { 500, 320, 260, 160 }, shape = "crate", color = "blue",
          on_click = function()
              if F.a3_segment_given or neo.has("spare_segment") then
                  E.thinks("I've got it.")
              elseif F.a3_jonas_asked then
                  neo.give("spare_segment")
                  E.thinks("Blue paint. Oof. Heavy.")
              else
                  E.thinks("A bull wheel segment, blue paint. Jonas will want it when he's ready.")
              end
          end },
        { id = "pinion", label = "PINION", rect = { 840, 340, 200, 130 }, shape = "crate", color = "steel",
          look = "A spare pinion. Not what's broken." },
    },
})

-- ── gear: the drive gear (picture) ──────────────────────────────────────────
E.scene("gear", {
    title = "The drive gear",
    picture = function() return F.a3_segment_given and "pictures/gear_fixed.png" or "pictures/gear.png" end,
    places = {
        { id = "wheel", label = "Bull wheel", rect = { 600, 200, 360, 360 },
          look = function()
              if F.a3_segment_given then return "A fresh blue segment, eight teeth." end
              return "Six teeth gone, and a gap where they were."
          end },
        { id = "poker", label = "Poker in the teeth", rect = { 530, 420, 240, 160 },
          when = function() return not F.a3_segment_given end,
          look = "A poker. Silver handle, the hotel's crest.",
          photo = function()
              if E.photo("ph_poker", "A poker jammed in the drive gear.", nil, "A poker with a silver handle, the hotel's crest of a bell over crossed keys, jammed between the bull wheel's teeth.") then
                  E.thinks("A bell over crossed keys. The hotel's own crest.")
                  E.journal(3)
                  E.check()
              else
                  E.thinks("I have that.")
              end
          end },
        { id = "governor", label = "Crank and governor", rect = { 1030, 160, 200, 460 },
          on_click = function()
              if F.a3_car_fixed then
                  E.thinks("All three marks on top. She runs.")
              elseif F.a3_segment_given then
                  E.gear_puzzle()
              else
                  E.thinks("No point cranking a broken wheel.")
              end
          end },
    },
})
