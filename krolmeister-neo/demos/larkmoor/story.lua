-- Part of the Krolmeister Project (2019-2026). MIT license.
-- The story's spine: the parts of the week, flags that write the journal and tick the tasks, the guest room bed
-- between parts, Grandpa's phone calls, documents read on screen, and the hints.

-- ── settings ────────────────────────────────────────────────────────────────
-- The two countdowns, in play time (they stop in conversations, menus and the journal; the player's option of no
-- timers, "No countdowns" in the menu, turns both off).
L.ROOM_MS = 40 * 60 * 1000
L.RACE_MS = 15 * 60 * 1000

local F, V = neo.flag, neo.var

-- ── the parts of the week ───────────────────────────────────────────────────
-- act1 (Monday afternoon), debrief (Monday evening), night1 (Tuesday 1 a.m.), day2 (Tuesday), night2 (Wednesday
-- 12:50 a.m.), day3 (Wednesday), night3 (Thursday 1 a.m.), ending, epilogue (Friday).
function L.part() return V.part or "act1" end
function L.is(...)
    local now = L.part()
    for i = 1, select("#", ...) do
        if select(i, ...) == now then return true end
    end
    return false
end
function L.night() return L.is("night1", "night2", "night3") end

-- A scene whose every place also takes the phone (using it on anything calls Grandpa).
local function phone_on_item(item)
    if item == "phone" then
        L.call()
        return true
    end
    return false
end
function L.scene(id, def)
    local function fix(list)
        for _, p in ipairs(list or {}) do
            if not p.on_item then p.on_item = phone_on_item end
        end
    end
    fix(def.places)
    for _, f in ipairs(def.facings or {}) do fix(f.places) end
    return neo.scene(id, def)
end

-- ── the journal, by the flag that writes each entry ─────────────────────────
L.entries = {
    start = {
        { "j01", "Monday. Larkmoor's escape room test run. Built by a toymaker in 1891. Grandpa says he stopped making toys in 1924 and never said why." },
    },
    a1_trail1_found = {
        { "j02", "The songbird had a secret drawer that isn't in the room's script: a photo of a girl at a bench, \"A.Q., the week before\", and a card: \"When my clock strikes one, listen to the parlor. J.H.\"" },
        { "ph_ada", "Photo: the girl at the bench. \"A.Q., the week before.\"",
          { photo = "pictures/ph-ada.png", alt = "On the bench the model stands with its head pointing forward, its wings raised high, its tail fanned out." } },
        { "ph_card", "Photo: the card from the songbird.",
          { photo = "pictures/ph-card.png", alt = "When my clock strikes one, listen to the parlor. J.H." } },
    },
    a1_cam_found = {
        { "j03", "The toy soldier had a brass cam inside: \"For the Clerk's feet. Notch to the sun, or he walks in circles.\"" },
        { "ph_cam", "Photo: the cam and its paper.",
          { photo = "pictures/ph-cam.png", alt = "For the Clerk's feet. Notch to the sun, or he walks in circles." } },
    },
    e2_ada = {
        { "j05", "Grandpa: Josiah's apprentice, Ada Quill, vanished the same week in 1924. The village blamed him." },
    },
    n1_done = {
        { "j06", "1 a.m.: a music box played in the parlor. When I got there it was shutting. Footsteps behind the wall." },
    },
    n1_clerk_moved = {
        { "j06b", "And the Clerk has moved: he faces the bookcase now, his back open." },
    },
    d2_gus_clocks = { { "j07", "Gus wound every clock in the house on Monday, the first time in decades." } },
    k_clock_wire = { { "j08", "A wire runs from the tall clock into the parlor wall." } },
    e3_clock_story = { { "j09", "1958 interview: the parlor box played at one every night while Josiah lived." } },
    photoA_done = {
        { "j10a", "Old photos: the study once had a door under the owl. Josiah's hand turned the owl's head toward it." },
        { "ph_study_now", "Photo: the study now, where the old camera stood.", { photo = "pictures/pair-a-now.png", alt = "A tall bookcase where the door was, the owl on top." } },
    },
    photoB_done = {
        { "j10b", "Old photos: the kitchen had a hatch by the range. A dresser stands in front of it now." },
        { "ph_kitchen_now", "Photo: the kitchen now.", { photo = "pictures/pair-b-now.png", alt = "A huge painted dresser covers the wall beside the range." } },
    },
    photoC_done = {
        { "j10c", "Old photos: the attic window was a lit workshop in 1924." },
        { "ph_lawn_now", "Photo: the house now.", { photo = "pictures/pair-c-now.png", alt = "The gable window, shuttered and half hidden in ivy." } },
    },
    k_clocks_julian = { { "j11", "The clocks were Julian's idea." } },
    k_recordings = { { "j12", "Toby copies the room's recordings to Julian every night." } },
    n2_recorded = {
        { "j13", "I recorded the box. Its tune is six notes; the pins are clear on video." },
        { "vid_musicbox", "Video: the music box at one.",
          { photo = "pictures/musicbox-playing.png", recording = "sounds/musicbox-tune.wav",
            alt = "From the seam: row five, row three, row one, row three, row five, row eight, counting rows from the bottom." } },
    },
    n2_bootprints_photo = {
        { "ph_bootprints", "Photo: fresh boot prints in the passage. Size eleven, maybe.", { photo = "pictures/ph-bootprints.png", alt = "Big boot prints in a hundred years of dust." } },
    },
    n2_winch_seen = { { "j14", "Behind the bookcase: a passage, fresh boot prints and a lock with eight keys: HER SONG." } },
    d3_notebook_seen = {
        { "j15", "Josiah's notebook: \"Her song opens the lift.\"" },
        { "ph_notebook", "Photo: the page of Josiah's notebook.", { photo = "pictures/ph-notebook.png",
          alt = "1937. I have taught the house her song, since I cannot sing it to her. Her song opens the lift. Low to the left, as on my cylinders; begin at the seam." } },
    },
    car_note_read = { { "j16", "The lift came down after a hundred years. Its note: \"Send my Clerk. He knows the latch.\"" } },
    d3_odile_reveal = { { "j17", "Odile is Ada's granddaughter. Ada became an aircraft engineer." } },
    d3_julian_interview = {
        { "j18", "Julian, on camera: \"I go home at six every night.\"" },
        { "vid_julian", "Video: my interview with Julian.", { photo = "pictures/ph-julian.png", alt = "Julian: Magical. During the day. I go home at six every night, sharp." } },
    },
    n3_started = { { "j19", "Someone's chiseling through the attic stairs. Julian." } },
    case_open = { { "j20", "The Skylark. Ada's letter. Josiah's reply." } },
    epilogue_flew = { { "j21", "Friday: the Skylark flew." } },
}

-- ── the tasks of each part, each with what makes it done ────────────────────
L.tasks = {
    act1 = { { "escape", "Escape the Inventor's Study", function() return F.a1_escaped end } },
    night1 = { { "music", "Find out where the music is coming from", function() return F.n1_done end } },
    day2 = {
        { "beatrice", "Ask Beatrice about Larkmoor's past", function() return F.d2_beatrice_album end },
        { "gus", "Ask Gus about the noises", function() return F.d2_gus_clocks end },
        { "photos", "Match the old photographs (the study and the kitchen)", function() return F.photoA_done and F.photoB_done end },
        { "photo_c", "Optional: match the third old photograph", function() return F.photoC_done end },
        { "grandpa", "Tell Grandpa about the music", function() return F.e3_clock_story end },
        { "parlor", "Be in the parlor at one", function() return F.n2_recorded end },
    },
    night2 = {
        { "follow", "Follow the footsteps", function() return F.passage_open end },
        { "behind", "See what's behind the bookcase", function() return F.n2_winch_seen end },
    },
    day3 = {
        { "song", "Work out HER SONG", function() return F.musiclock_solved end },
        { "lift", "Find where the lift stops", function() return F.dresser_moved end },
        { "car", "See what the lift brought down", function() return F.car_note_read end },
        { "clerk_key", "Get the Clerk's key", function() return neo.has("clerk_key") or F.clerk_tested end },
        { "odile", "Optional: show Odile the photo", function() return F.d3_odile_reveal end },
        { "interview", "Optional: interview Julian for the show", function() return F.d3_julian_interview end },
    },
    night3 = {
        { "feet", "Fix the Clerk's feet", function() return F.clerk_tested end },
        { "send", "Send the Clerk up", function() return F.ladder_down end },
        { "case", "Open the case", function() return F.case_open end },
    },
}

-- Ticks every task whose condition holds.
function L.update()
    for _, list in pairs(L.tasks) do
        for _, t in ipairs(list) do
            if neo.tasks.has(t[1]) and not neo.tasks.is_done(t[1]) and t[3]() then neo.tasks.done(t[1]) end
        end
    end
end

-- Sets a flag, writes its journal entries and ticks the tasks it finishes.
function L.mark(name)
    F[name] = true
    for _, e in ipairs(L.entries[name] or {}) do neo.journal.add(e[1], e[2], e[3]) end
    L.update()
end

-- ── moving from part to part ────────────────────────────────────────────────
function L.begin(part)
    V.part = part
    for _, t in ipairs(L.tasks[part] or {}) do neo.tasks.add(t[1], t[2]) end
    L.update()
    if part == "debrief" then
        neo.clock.set(1, "18:00")
        neo.go("lobby")
        neo.talk("debrief")
    elseif part == "night1" then
        neo.clock.set(2, "01:00")
        neo.go("guestroom")
        neo.sound("sounds/musicbox-faint.wav")
        neo.say("narrator", "[Faint music, somewhere nearby.]")
        neo.say("player", "Music? At one in the morning?")
    elseif part == "day2" then
        neo.clock.set(2, "08:00")
        neo.say("narrator", "[Tuesday morning.]")
    elseif part == "night2" then
        neo.clock.set(3, "00:50")
        neo.say("narrator", "[Wednesday, ten to one in the morning.]")
        neo.say("player", "Twelve-fifty. Camera, cardigan. Parlor.")
    elseif part == "day3" then
        neo.clock.set(3, "08:00")
        neo.say("narrator", "[Wednesday morning.]")
    elseif part == "night3" then
        neo.clock.set(4, "01:00")
        -- (Beatrice has her old photos back.)
        for _, item in ipairs({ "oldphoto_study", "oldphoto_kitchen", "oldphoto_lawn" }) do neo.take(item) end
        L.mark("n3_started")
        neo.sound("sounds/shout.wav")
        neo.say("narrator", "[Thursday, one in the morning. A shout from downstairs.]")
        neo.say("player", "Gus?")
        neo.checkpoint("night3_start")
    elseif part == "epilogue" then
        neo.clock.set(5, "10:00")
    end
end

-- The guest room's bed: the end of a part, once its goals are met.
function L.bed()
    local p = L.part()
    local function say(t) neo.say("player", t) end
    if p == "night1" then
        if not F.n1_done then return say("Not with music playing. I have to see.") end
        say("Back to sleep. If I can.")
        return L.begin("day2")
    elseif p == "day2" then
        if not F.photoA_done then return say("Those old photos are bugging me.") end
        if not F.e3_clock_story then return say("I should tell Grandpa about the music first.") end
        say("Alarm set for twelve-fifty. Parlor at one.")
        return L.begin("night2")
    elseif p == "night2" then
        if not F.n2_recorded then return say("Not before one. The parlor.") end
        if not (F.passage_open and F.n2_winch_seen) then return say("Not yet. Where did those footsteps go?") end
        say("Sleep. Then find out whose song.")
        return L.begin("day3")
    elseif p == "day3" then
        if not F.car_note_read then return say("Not till I know what that lock opens.") end
        if not neo.has("clerk_key") then return say("If I'm sending the Clerk, I need his key.") end
        say("Tomorrow, the Clerk. Tonight, sleep. If I can.")
        return L.begin("night3")
    elseif p == "night3" then
        return say("Sleep? Someone's breaking into the workshop!")
    end
    say("Not now.")
end

-- ── Grandpa's calls ─────────────────────────────────────────────────────────
-- The latest call whose condition holds plays; an earlier one that holds and has not played (calls 2 and 3 only)
-- plays first, then "And another thing, Grandpa." Each plays once; after that, his default line.
local function E(t) return { "edmund", t } end
local function M(t) return { "player", t } end
L.calls = {
    {
        when = function() return L.is("act1") and not F.a1_briefed end,
        lines = { E("Margo! Are you at Larkmoor? Isn't it splendid?"),
            E("Josiah Hollin built it in 1891. Toys that walked, sang, turned cartwheels."),
            E("Then in 1924 he stopped. Never made another toy. Never said why."),
            M("Maybe he got bored."),
            E("Nobody gets bored of cartwheels. Have fun, and take notes for me!") },
    },
    {
        catch = true,
        when = function() return not L.is("act1", "debrief") and F.a1_trail1_found end,
        lines = { M("Grandpa, who's \"A.Q.\"? There was a photo in the room. 1924."),
            E("A.Q.... Ada Quill! Josiah's apprentice. A girl, very clever."),
            E("She vanished the very week he stopped making toys."),
            E("The constable questioned him. He never said a word. The village said the worst."),
            M("That's awful."),
            E("It's in my volume twelve, in a footnote. I never liked that footnote.") },
        run = function() L.mark("e2_ada") end,
    },
    {
        catch = true,
        when = function() return L.is("day2") and F.n1_done end,
        lines = function()
            local out = { M("Grandpa, a music box played here at one in the morning. By itself."),
                E("At one! Now that rings a bell. Or a chime."),
                E("Years ago I found an old interview, from 1958, with Larkmoor's housekeeper."),
                E("She said the parlor box played at one every night while Josiah lived."),
                E("He'd sit beside it in his dressing gown. After he died, it never played again.") }
            if F.k_clock_wire then
                out[#out + 1] = M("There's a wire from the tall clock into the parlor wall.")
                out[#out + 1] = E("Clockwork calling clockwork. Very Hollin.")
            end
            out[#out + 1] = M("So if I'm in the parlor at one...")
            out[#out + 1] = E("Take your camera. And a cardigan.")
            return out
        end,
        run = function() L.mark("e3_clock_story") end,
    },
    {
        when = function() return L.is("day3") and neo.journal.has("ph_ada") end,
        lines = function()
            local out = { E("You sound busy. Found your Ada?"),
                M("I think she flew. Her model in the photo has wings."),
                E("Wings! Oh, that reminds me. An air show, 1979. I was twenty-five."),
                E("An old engineer, sharp as a tack. She said her first wings were clock springs."),
                E("Made in a toymaker's attic, she said. Mrs. Fairweather, her name was.") }
            if F.k_odile_name then
                out[#out + 1] = M("Fairweather? Grandpa, that's Odile's name.")
                out[#out + 1] = E("Is it? Well. I do tell a good story by accident.")
            end
            return out
        end,
        run = function() L.mark("e4_fairweather") end,
    },
    {
        when = function() return L.is("night3") and F.race_started and not F.case_open end,
        lines = { E("Mmph. Margo? It's the middle of the night."),
            M("Grandpa, someone's breaking into the workshop. I'm getting there first."),
            E("Then don't stand there talking to me! Go! Call me after!") },
    },
    {
        when = function() return L.is("epilogue") end,
        lines = { E("Well? Did it fly?"),
            M("It flew. Ada's name is on it."),
            E("Then I'll rewrite that footnote. In fact, I'll write a chapter.") },
    },
}

function L.call()
    if not neo.has("phone") or neo.talking() then return end
    local latest
    for n = #L.calls, 1, -1 do
        if not F["call" .. n] and L.calls[n].when() then
            latest = n
            break
        end
    end
    local order = {}
    if latest then
        for n = 1, latest - 1 do
            local c = L.calls[n]
            if c.catch and not F["call" .. n] and c.when() then order[#order + 1] = n end
        end
        order[#order + 1] = latest
    end
    local nodes = {}
    if #order == 0 then
        nodes.c1 = { say = { E("Margo! I'm in the middle of a sentence. A long one. Call me when there's news.") } }
    end
    for i, n in ipairs(order) do
        local c = L.calls[n]
        nodes["c" .. i] = { say = c.lines, set = { ["call" .. n] = true }, run = c.run }
        if i < #order then
            nodes["c" .. i].go = "a" .. i
            nodes["a" .. i] = { say = { M("And another thing, Grandpa.") }, go = "c" .. (i + 1) }
        end
    end
    neo.conversation("call", { with = "edmund", start = "c1", sketch = false, nodes = nodes, on_end = L.after_call })
    neo.sound("sounds/ring.wav")
    neo.talk("call")
end

function L.after_call()
    if L.is("epilogue") and F.call6 then L.finish() end
end

-- ── documents: read on screen as a sheet of paper ───────────────────────────
L.docs = {
    doc_script1 = { title = "Script card: Act One",
        text = "ACT ONE. The year is 1924. Your rival arrives at midnight to steal the inventor's patent. Find it before he does, and escape his study. The inventor's toys will help those who listen." },
    patent_drawing = { title = "Patent drawing",
        text = "HOLLIN'S PATENT JACK LOCK. Each toy remembers the year it was born. Give each its last figure, then turn me.\n\n(A drawing of the jack-in-the-box: four dials, marked elephant, horse, top and soldier, and a crank in its side.)" },
    doc_notebook = { title = "Josiah's notebook",
        text = "1937. I have taught the house her song, since I cannot sing it to her. Her song opens the lift. Low to the left, as on my cylinders; begin at the seam. The rest is up to whoever listens." },
    doc_car_note = { title = "A note in the dumbwaiter car", text = "Send my Clerk. He knows the latch. J.H." },
    doc_ada_letter = { title = "Ada's letter, 1924",
        text = "Mr. Hollin, I am leaving tonight on the one o'clock mail. I have a place at the aircraft works, and I mean to keep it. The Skylark is yours, I suppose, since I built it in your workshop. But it is not a Hollin toy. It flew because I made it fly. I won't be anybody's secret. Please don't come looking for me until you can put my name on it. Thank you for teaching me. I mean that too. Ada Quill." },
    doc_josiah_letter = { title = "Josiah's reply, 1938 (never sent)",
        text = "Ada, I have your letter by heart. You were right, and I was a proud old fool. I shut the workshop the day you left, because I could not bear to make toys with my name on them and not yours on the best of them. I have never known where to send this. So I have hidden the way here inside my toys, and I have asked the house to sing your song at the hour you left. Whoever finds this: her name is Ada Quill, and she made the Skylark. Please tell everyone. Josiah Hollin." },
}

-- Opens a document; `after` runs once it is put down.
function L.read(id, after)
    local d = L.docs[id]
    if not d then return end
    F["read_" .. id] = true
    neo.sound("sounds/paper.wav")
    neo.puzzle.custom({
        id = "read_" .. id,
        title = d.title,
        color = { 40, 34, 30 },
        draw = function(_, draw)
            draw.fill(140, 64, 1000, 600, "paper")
            draw.frame(140, 64, 1000, 600, "wood", 5)
            draw.text(d.text, 184, 100, 912, 540, 24, "ink", -1, false)
        end,
        on_leave = function() if after then after() end end,
    })
end

-- ── hints ───────────────────────────────────────────────────────────────────
-- In the escape room Toby gives them on the intercom, in three steps per puzzle (counted for the debrief); after
-- that Margo thinks things over. Each hint holds while its puzzle is the earliest one unsolved.
local toby_lead = { "Hint time!", "Okay, a bigger nudge.", "Here's the answer, but you didn't hear it from me." }
local function room_hint(id, when, steps)
    local list = {}
    for i = 1, 3 do
        list[i] = function()
            V.a1_hints_used = (V.a1_hints_used or 0) + 1
            return neo.text(toby_lead[i]) .. " " .. neo.text(steps[i])
        end
    end
    list[4] = "That's all I've got for that one. You can do it!"
    return { id = id, when = when, steps = list }
end
local function in_room() return L.toby_gives_hints() end
local function has_ph(id) return neo.journal.has(id) end

L.hint_list = {
    { when = function() return L.is("act1") and not F.a1_briefed end, text = "Toby's waiting to start the briefing." },
    { when = function() return L.is("act1") and not F.room_started end, text = "Through the green door. The room's waiting." },
    room_hint("p1", function() return in_room() and not F.a1_drawer_open end, {
        "That elephant is the lock. Somewhere in this room she shows you how she likes to stand.",
        "Have a look at the big parade poster.",
        "Trunk up, ears forward, tail curled." }),
    room_hint("p2", function() return in_room() and not F.a1_cabinet_open end, {
        "The songbird hasn't sung in years. Something you've found winds things up.",
        "Each of its notes has a color on the post. Sing it back on the cabinet.",
        "Green, orange, yellow, red, blue." }),
    room_hint("p3", function() return in_room() and not F.a1_shelf_done end, {
        "Every toy on that shelf has a birthday stamped underneath.",
        "Oldest on the left. Pick each one up and look at its base.",
        "Elephant, horse, top, soldier." }),
    room_hint("p4", function() return in_room() and not F.a1_escaped end, {
        "The patent drawing from the cabinet explains this lock.",
        "Each dial wants the last figure of its toy's year.",
        "Nine, five, two, one. Then the crank." }),
    { when = function() return L.is("night1") and not F.n1_done end, text = "That music came from this floor. The parlor?" },
    { when = function() return L.is("night1") end, text = "Nothing more tonight. Back to bed." },
    { when = function() return L.is("day2") and not F.d2_beatrice_album end, text = "Beatrice runs the archive. She'd know the house's history." },
    { id = "p5", when = function() return L.is("day2", "day3") and F.d2_beatrice_album and not (F.photoA_done and F.photoB_done) end,
      steps = { "Beatrice's three puzzling photos were all taken here at Larkmoor.",
          "Take each one to its place. Look for where the camera stood.",
          "Study: the bookcase. Kitchen: beside the range. Lawn: the gable window." } },
    { when = function() return L.is("day2") and not F.e3_clock_story end, text = "Grandpa always has a story. Call him about the music." },
    { when = function() return L.is("day2") end, text = "Bed early. Then the parlor, at one." },
    { when = function() return L.is("night2") and not F.n2_recorded end, text = "The parlor, at one. Camera ready." },
    { id = "n2", when = function() return L.is("night2") and not F.n2_winch_seen end,
      steps = { "Those footsteps went downstairs. Follow them.",
          "In the old photo, Josiah's hand turns the owl's head on the study bookcase.",
          "Turn the owl in the study, then go through the gap behind the bookcase." } },
    { when = function() return L.is("night2") end, text = "That's enough for one night. Bed." },
    { when = function() return L.is("day3") and not F.d3_notebook_seen end, text = "Tell Beatrice what I found behind the bookcase." },
    { id = "p7", when = function() return L.is("day3") and not F.musiclock_solved end,
      steps = { "Eight keys, like a little piano. Where have you heard a six-note song?",
          "Your video of the music box shows the pins. Bottom row is the leftmost key. Start at the seam.",
          "Five, three, one, three, five, eight." } },
    { when = function() return L.is("day3") and not F.dresser_moved and not F.photoB_done end,
      text = "The car stopped behind the kitchen wall. One of the old photos showed a hatch there." },
    { when = function() return L.is("day3") and not F.dresser_moved end, text = "Gus could help me move that dresser." },
    { when = function() return L.is("day3") and not F.car_note_read end, text = "The hatch is open. What did the lift bring down?" },
    { when = function() return L.is("day3") and not neo.has("clerk_key") end, text = "The Clerk needs a key. Who holds the old keys?" },
    { when = function() return L.is("day3") end, text = "Tomorrow, the Clerk. Bed." },
    { when = function() return L.is("night3") and not F.race_started end, text = "That shout came from downstairs. The study?" },
    { when = function() return L.is("night3") and not neo.has("cam") and not F.cam_fitted end,
      text = "Gus said the man ran into the wall. Did he drop anything?" },
    { id = "p8", when = function() return L.is("night3") and not F.clerk_tested end,
      steps = { "The cam came wrapped in a note. You photographed it.",
          "The note says where the notch should point.",
          "Notch to the sun, then wind him." } },
    { id = "p9", when = function() return L.is("night3") and not F.ladder_down end,
      steps = { "That box wants to know how heavy the load is.",
          "The Clerk's weight is stamped under his foot. Make it out of the weights.",
          "Four, two and one. Then crank up twice." } },
    { id = "p10", when = function() return L.is("night3") and not F.case_open end,
      steps = { "The Clerk pulled the latch. The pantry ceiling, then the case in the workshop: you've seen this model before, in an old photograph.",
          "Ada's photo from the songbird shows it on her bench. Set the brass lark the same way.",
          "Head forward, wings raised, tail fanned." } },
    { when = function() return not F.ending_done and F.case_open end, text = "The letters on the bench. Read them both." },
}
neo.hints(L.hint_list)

-- ── a new game ──────────────────────────────────────────────────────────────
neo.on_start(function()
    V.part = "act1"
    L.mark("start")
    for _, t in ipairs(L.tasks.act1) do neo.tasks.add(t[1], t[2]) end
    neo.give("camera")
    neo.give("phone")
    neo.say("toby", "Welcome, welcome! I'm Toby, your host. You're our very first players!")
    neo.say("toby", "Mingle a minute. Come and see me when you're ready for the briefing.")
end)
