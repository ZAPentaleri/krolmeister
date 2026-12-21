-- Part of the Krolmeister Project (2019-2026). MIT license.
-- Days 2 and 3 (Tuesday and Wednesday): the conversations, the old photographs matched to the house as it is now,
-- the music lock in the passage, and the dumbwaiter car it brings down.

local F, V = neo.flag, neo.var
local function say(t) neo.say("player", t) end
local function M(t) return { "player", t } end
local function T(t) return { "toby", t } end
local function J(t) return { "julian", t } end
local function O(t) return { "odile", t } end
local function B(t) return { "beatrice", t } end
local function G(t) return { "gus", t } end
local function N(t) return { "narrator", t } end

-- ── Day 2 ───────────────────────────────────────────────────────────────────
neo.conversation("beatrice_day2", {
    with = "beatrice", start = "hello",
    nodes = {
        hello = {
            set = { met_b2 = true },
            say = { B("Good morning. Sleep well?"), M("A music box woke me. In the parlor. At one."),
                B("That box hasn't played in my lifetime. The lid's been stuck forever.") },
            go = "menu",
        },
        menu = {
            replies = {
                { "Tell me about Josiah.", say = { B("My great-uncle. A genius, they say. And after 1924, a hermit."),
                    B("You'll hear the village stories. I've heard them for sixty years.") } },
                { "What happened to Ada Quill?", when = function() return F.call2 end,
                  say = { B("Nobody knows. That's the trouble. A girl walks out, and a man won't speak."),
                      B("A century of whispers, and the Trust gets the bill.") } },
                { "Can I see the archive for my show?", when = function() return not F.d2_beatrice_album end,
                  say = { B("Help yourself. Here's the album. Three photos I never could place."),
                      B("The study in 1912, the kitchen in 1912, the house in 1924. Something's wrong with each."),
                      B("Take them, if you like. Bring them back.") },
                  run = function()
                      neo.give("oldphoto_study")
                      neo.give("oldphoto_kitchen")
                      neo.give("oldphoto_lawn")
                      L.mark("d2_beatrice_album")
                  end },
                { "Who wound the clocks?", when = function() return F.d2_gus_clocks end,
                  say = { B("Gus, at my asking. Julian's idea, actually. \"For atmosphere.\"") },
                  run = function() L.mark("k_clocks_julian") end },
                { "Thanks.", done = true },
            },
        },
    },
})

neo.conversation("gus_day2", {
    with = "gus", start = "hello",
    nodes = {
        hello = {
            say = { G("Kettle's on. Don't touch the dresser, it's older than me.") },
            replies = {
                { "Did you hear music last night?", say = { G("Might have. Might not. I've been here thirty years. I've heard plenty.") } },
                { "Were the clocks always going?",
                  say = { G("Stopped, every one, my whole time here. Wound them all Monday morning."),
                      G("Mrs. Oakes wanted them going for the launch. Even that big one on the landing.") },
                  run = function() L.mark("d2_gus_clocks") end },
                { "Have you seen anything strange?", when = function() return F.d2_gus_clocks end,
                  say = { G("...Things moved. The Clerk. A door left open. I put it back and say nothing."),
                      G("A man my age doesn't want to be the one who says \"ghost.\"") } },
                { "See you later.", done = true },
            },
        },
    },
})

neo.conversation("toby_day2", {
    with = "toby", start = "hello",
    nodes = {
        hello = {
            say = { T("Morning! The fog machine is fighting me. The fog machine is winning.") },
            replies = {
                { "Does the study stay locked at night?", say = { T("Locked at six. Julian's got a key, and me. And Gus, he has all of them.") } },
                { "What does Julian do with the recordings?", when = function() return F.a1_trail1_found end,
                  say = { T("Oh, you noticed the mics. I copy every session to his laptop each night."),
                      T("He says it's for \"player research.\" Bit creepy, honestly. Don't tell him I said.") },
                  run = function() L.mark("k_recordings") end },
                { "Can I film in the study today?", say = { T("All yours. Just don't solve anything, I'll have to reset it.") } },
                { "Bye, Toby.", done = true },
            },
        },
    },
})

neo.conversation("julian_day2", {
    with = "julian", start = "hello", sketch = true,
    nodes = {
        hello = {
            say = { J("Margo. Filming the room? Good. Make it look expensive.") },
            replies = {
                { "Where are the photo and the cam now?", say = function()
                    local out = { J("Back in the archive, where they belong.") }
                    if F.k_julian_copied then out[#out + 1] = M("(The archive box was empty.)") end
                    return out
                end },
                { "Did you know about the songbird's drawer?", say = { J("Of course not. What a lovely surprise. For the players.") } },
                { "Bye.", done = true },
            },
        },
    },
})

neo.conversation("odile_day2", {
    with = "odile", start = "hello",
    nodes = {
        hello = {
            say = { O("I came back to look at the portraits. Retired people have time.") },
            replies = {
                { "What old story caught your eye?", say = { O("The apprentice who vanished. My grandmother learned clockwork at a big house."),
                    O("She never said which. She never said much about it at all.") } },
                { "See you, Odile.", done = true },
            },
        },
    },
})

-- ── P5: old and new ─────────────────────────────────────────────────────────
-- Each old photo taken to its place: Margo photographs the scene as it is now, then finds what has changed. The
-- difference's box is in the "now" picture's own points (600 by 450).
L.PAIRS = {
    A = { flag = "photoA_done", know = "k_owl_door", item = "oldphoto_study", title = "Old and new: the study",
          old = "pictures/pair-a-old.png", now = "pictures/pair-a-now.png", old_label = "The study, 1912",
          change = { 324, 44, 152, 372 },
          line = "There was a door under the owl. And Josiah's hand is on the owl's head. Turned toward the door." },
    B = { flag = "photoB_done", know = "k_kitchen_hatch", item = "oldphoto_kitchen", title = "Old and new: the kitchen",
          old = "pictures/pair-b-old.png", now = "pictures/pair-b-now.png", old_label = "The kitchen, 1912",
          change = { 224, 80, 320, 336 },
          line = "A hatch beside the range. Now there's a dresser in the way." },
    C = { flag = "photoC_done", know = "k_attic_workshop", item = "oldphoto_lawn", title = "Old and new: the house",
          old = "pictures/pair-c-old.png", now = "pictures/pair-c-now.png", old_label = "The house, 1924",
          change = { 244, 36, 112, 112 },
          line = "In 1924 the gable window was open and lit. A workshop, up in the attic." },
}

function L.camera_spot(pair)
    neo.sound("sounds/camera.wav")
    say("This is where the camera stood.")
    L.compare(pair)
end

function L.compare(pair)
    local d = L.PAIRS[pair]
    neo.puzzle.custom({
        id = "photo" .. pair,
        title = d.title,
        prompt = "The old photograph on the left, mine on the right. What has changed?",
        color = { 36, 32, 30 },
        draw = function(p, draw)
            local ox, nx, y = 24, 656, 112
            draw.picture(d.old, ox, y, 600, 450)
            draw.picture(d.now, nx, y, 600, 450)
            draw.frame(ox, y, 600, 450, "cream", 3)
            draw.frame(nx, y, 600, 450, "cream", 3)
            draw.text(d.old_label, ox, y + 460, 600, 32, 22, "cream", 0, false)
            draw.text("Now", nx, y + 460, 600, 32, 22, "cream", 0, false)
            local same = function() say("Same as it was.") end
            draw.spot("old", ox, y, 600, 450, same, "look")
            draw.spot("same", nx, y, 600, 450, same, "look")
            local c = d.change
            draw.spot("change", nx + c[1], y + c[2], c[3], c[4], function() p.solve() end, "look")
        end,
        on_solve = function()
            say(d.line)
            -- (The old photo goes back in Beatrice's album.)
            neo.take(d.item)
            F[d.know] = true
            L.mark(d.flag)
        end,
    })
end

-- ── P7: the music lock ──────────────────────────────────────────────────────
local HER_SONG = { 5, 3, 1, 3, 5, 8 }

function L.music_lock()
    if not F.n2_winch_seen then
        say("\"Her song.\" Eight keys. Like a tiny piano.")
        L.mark("n2_winch_seen")
    end
    if F.musiclock_solved then return say("The brake's off. The winch has done its work.") end
    neo.puzzle.custom({
        id = "musiclock",
        title = "The music lock",
        picture = "pictures/winch-lock.png",
        enter = function(p) p.state.pressed, p.state.down = {}, nil end,
        -- (Its answer for the editor's Check solvable: her song on the keys.)
        solve = function()
            local out = {}
            for _, k in ipairs(HER_SONG) do out[#out + 1] = "click puzzle:key:" .. k end
            return out
        end,
        tick = function(p, ms)
            if p.state.down then
                p.state.down_ms = (p.state.down_ms or 0) - ms
                if p.state.down_ms <= 0 then p.state.down = nil end
            end
        end,
        draw = function(p, draw)
            draw.text("HER SONG", 514, 175, 252, 30, 22, "ink", 0, true)
            -- (Eight ivory keys, lowest at the left: each a little narrower and shorter to the right.)
            local x = 298
            for k = 1, 8 do
                local w, h = 94 - k * 4, 270 - k * 11
                local pressed = p.state.down == k
                local top = 270 + (pressed and 7 or 0)
                draw.fill(x, top, w, h, pressed and { 214, 204, 180 } or { 246, 240, 222 })
                draw.frame(x, top, w, h, { 90, 80, 60 }, 3)
                draw.text(tostring(k), x, top + h - 38, w, 30, 18, { 120, 110, 90 }, 0, false)
                draw.spot("key:" .. k, x, 270, w, h + 7, function()
                    p.state.down, p.state.down_ms = k, 250
                    neo.sound("sounds/key" .. k .. ".wav")
                    local pressed_list = p.state.pressed
                    pressed_list[#pressed_list + 1] = k
                    if #pressed_list < 6 then return end
                    local right = true
                    for i = 1, 6 do right = right and pressed_list[i] == HER_SONG[i] end
                    if right then
                        p.solve()
                    else
                        p.state.pressed = {}
                        neo.sound("sounds/clunk.wav")
                        neo.say("narrator", "[Clunk. The keys spring back.]")
                    end
                end)
                x = x + w + 11
            end
        end,
        on_solve = function()
            neo.sound("sounds/rumble.wav")
            neo.say("narrator", "[The brake lets go. Something heavy rumbles down inside the wall.]")
            say("Something's coming down. To the kitchen.")
            V.car_level = 0
            L.mark("car_down")
            L.mark("musiclock_solved")
            if not F.dresser_moved then say("It stopped behind the kitchen wall. Behind that dresser.") end
        end,
    })
end

-- Whether the dumbwaiter car is at the kitchen hatch.
function L.car_here() return F.car_down and (V.car_level or 0) == 0 end

-- ── Day 3 ───────────────────────────────────────────────────────────────────
neo.conversation("beatrice_day3", {
    with = "beatrice", start = "hello",
    nodes = {
        hello = {
            set = { met_b3 = true },
            say = { M("There's a passage behind the study bookcase. With a lock that says \"Her song.\""),
                B("Behind the room? Julian built right up to that bookcase. Insisted on keeping it."),
                B("Wait here."), N("[The safe's door creaks.]"),
                B("Josiah's last notebook. I keep it locked up because of what it says.") },
            run = function()
                neo.sound("sounds/creak.wav")
                L.mark("d3_notebook_seen")
            end,
            go = "menu",
        },
        menu = {
            replies = {
                { "What does his will say?", say = { B("\"The workshop is hers. Let the house tell it when someone listens.\""),
                    B("We always thought \"hers\" meant my grandmother. She never found it.") } },
                { "Did you give Julian a key to the attic?", say = { B("He asked this morning. I told him there's no key. It's bricks."),
                    B("He didn't like that answer.") } },
                { "The lift brought down a note. \"Send my Clerk.\"",
                  when = function() return F.car_note_read and not F.got_clerk_key end,
                  say = { B("The Clerk. Then you'll want his key. It's been on my ring since I was a girl."),
                      B("Bring him back in one piece.") },
                  run = function()
                      F.got_clerk_key = true
                      neo.give("clerk_key")
                      L.update()
                  end },
                { "I think the attic was a workshop.", when = function() return F.photoC_done end,
                  say = { B("It was. Sealed in 1924. Nobody's been up since.") } },
                { "Thanks.", done = true },
            },
        },
    },
    on_end = function()
        if not F.read_doc_notebook then L.read("doc_notebook") end
    end,
})

neo.conversation("gus_day3", {
    with = "gus", start = "hello",
    nodes = {
        hello = {
            say = { G("You again. Tea?") },
            replies = {
                { "Can we move the dresser?", when = function() return F.photoB_done and not F.dresser_moved end,
                  say = { G("That dresser? Why?"), M("(She shows him the 1912 photo.) There's a hatch behind it. Look."),
                      G("Well I never. Thirty years and I never... Give me a hand."),
                      N("[The dresser scrapes aside. Plates rattle.]") },
                  run = function()
                      neo.sound("sounds/scrape.wav")
                      L.mark("dresser_moved")
                  end },
                { "Can we move the dresser?", when = function() return not F.photoB_done and not F.dresser_moved end,
                  say = { G("Not without a reason. It's heavier than it looks, and it looks heavy.") } },
                { "Do you do rounds at night?", say = { G("Every night I can't sleep, which is most of them. That flashlight in the hall was me."),
                    G("But I don't walk inside walls, miss. I'm not built for it.") } },
                { "Cheers, Gus.", done = true },
            },
        },
    },
})

neo.conversation("toby_day3", {
    with = "toby", start = "hello",
    nodes = {
        hello = {
            say = { T("Second test group canceled. Julian's been in a mood all morning.") },
            replies = {
                { "Did Julian want the bookcase kept?",
                  say = { T("Oh, he wouldn't build without it. Said it was \"load-bearing for the story.\"") },
                  set = { d3_toby_bookcase = true } },
                { "Bye.", done = true },
            },
        },
    },
})

neo.conversation("julian_day3", {
    with = "julian", start = "hello", sketch = true,
    nodes = {
        hello = {
            say = { J("Still here? You're keen.") },
            replies = {
                { "Can I interview you for my show?", once = true,
                  say = { J("Of course. Lighting's good here."), N("[Margo's camera is rolling.]"),
                      M("What's it like, working in a house like this?"),
                      J("Magical. During the day. I go home at six every night, sharp."),
                      M("Never here after dark?"), J("Never. Old houses, you know. They creak.") },
                  run = function()
                      neo.sound("sounds/camera.wav")
                      L.mark("d3_julian_interview")
                  end },
                { "Who has been walking in the walls?", say = { J("Mice, I imagine. Very large mice. Excuse me.") }, done = true },
                { "Bye.", done = true },
            },
        },
    },
})

neo.conversation("odile_day3", {
    with = "odile", start = "hello",
    nodes = {
        hello = {
            say = { O("I couldn't stay away. That photograph has been sitting on my chest.") },
            replies = {
                { "(Show her the photo of A.Q.) Is this who you think it is?",
                  when = function() return neo.journal.has("ph_ada") and not F.d3_odile_reveal end,
                  say = function()
                      local out = { O("(quietly) My grandmother had this face at seventy. The same frown at the same bench."),
                          O("Ada Fairweather. Born Ada Quill. She built aircraft for forty years."),
                          O("She said she learned clockwork \"at a big house.\" She never said she ran away from one.") }
                      if F.e4_fairweather then
                          out[#out + 1] = M("My grandpa met her once. At an air show.")
                          out[#out + 1] = O("Then he met a woman who never stopped talking about wings.")
                      end
                      return out
                  end,
                  run = function() L.mark("d3_odile_reveal") end },
                { "See you, Odile.", done = true },
            },
        },
    },
})
