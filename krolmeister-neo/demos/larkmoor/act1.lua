-- Part of the Krolmeister Project (2019-2026). MIT license.
-- Act 1, Monday afternoon: the lobby before the room, the escape room's four locks (the elephant, the songbird and
-- the cabinet, the toy shelf, the jack-in-the-box), its countdown and what happens when it runs out, the escape and
-- the debrief.

local F, V = neo.flag, neo.var
local function say(t) neo.say("player", t) end
local function T(t) return { "toby", t } end
local function I(t) return { "toby_ic", t } end
local function M(t) return { "player", t } end
local function J(t) return { "julian", t } end
local function O(t) return { "odile", t } end
local function B(t) return { "beatrice", t } end

-- ── the lobby, before the room ──────────────────────────────────────────────
neo.conversation("toby_lobby", {
    with = "toby", start = "hello",
    nodes = {
        hello = {
            say = { T("Big day! First group ever. Don't tell Julian I'm nervous.") },
            replies = {
                { "We're ready for the briefing.", go = "brief" },
                { "In a minute.", done = true },
            },
        },
        brief = {
            say = { T("Phones in the basket, please. No looking things up in there."),
                M("Can I keep my camera? I'm filming for my show."),
                J("Please do. I'm Julian Crake; I designed the room. Good footage sells tickets."),
                T("Here's the story. It's 1924.|A rival is coming to steal the inventor's patent."),
                T("You have forty minutes to find it and get out of his study."),
                T("Stuck? Press the brass intercom and I'll give you a hint. I'm always listening!"),
                O("Forty minutes. I've marked homework faster than that."),
                T("Whenever you're ready, through the green door!") },
            run = function()
                F.a1_briefed = true
                neo.take("phone")
            end,
        },
    },
})

neo.conversation("julian_lobby1", {
    with = "julian", start = "hello",
    nodes = {
        hello = {
            say = { J("Everything in that room is real, you know. Straight from the Larkmoor collection.") },
            replies = {
                { "Isn't that risky, with the real things?", say = { J("They've sat in boxes for a century. They should be played with. Carefully.") } },
                { "How did you find them all?", say = { J("Six months in the archive. Dust in places I didn't know I had.") } },
                { "See you after.", done = true },
            },
        },
    },
})

neo.conversation("odile_lobby", {
    with = "odile", start = "hello",
    nodes = {
        hello = {
            say = { O("Odile Fairweather. Retired. I taught science for forty years.") },
            replies = {
                { "What brings you to Larkmoor?", say = { O("A newspaper piece about the opening. An old story caught my eye."),
                    O("Something about an apprentice. Ask me after we win.") } },
                { "Ready to escape?", say = { O("Dear, I was born ready. Try to keep up.") } },
                { "Let's go.", done = true },
            },
        },
    },
})

-- ── the room starts; the countdown; time up ─────────────────────────────────
function L.start_room()
    F.room_started = true
    neo.sound("sounds/lock.wav")
    neo.say("narrator", "[The door locks behind them.]")
    neo.say("toby_ic", "Your forty minutes start... now! Good luck, inventors!")
    neo.countdown.start({ ms = L.ROOM_MS, on_end = "room_time_up", play = true })
    neo.checkpoint("room_start")
end

neo.on("room_time_up", function() neo.talk("room_time_up") end)
neo.conversation("room_time_up", {
    with = "toby_ic", start = "time", sketch = false,
    nodes = { time = { say = { I("And... time! Oh, so close. The rival got the patent this time."),
        I("Want another go? I'll reset everything.") } } },
    on_end = function() L.reset_room() end,
})

-- The room put back as it was at the start, keeping the off-script finds and their photos; a new second chance is
-- kept from there, and the loss is shown.
function L.reset_room()
    for _, f in ipairs({ "a1_drawer_open", "key_taken", "script_read", "a1_cabinet_open", "drawing_taken",
        "a1_shelf_done", "crank_taken", "crank_fitted", "solved.elephant", "solved.cabinet", "solved.shelf", "solved.jack" }) do
        F[f] = nil
    end
    for _, v in ipairs({ "el_trunk", "el_ears", "el_tail" }) do V[v] = nil end
    V.a1_hints_used = 0
    -- (Each try at the room starts Toby's hint steps again.)
    for _, id in ipairs({ "p1", "p2", "p3", "p4" }) do neo.hints_reset(id) end
    for _, item in ipairs({ "room_key", "patent_drawing", "crank" }) do neo.take(item) end
    neo.countdown.start({ ms = L.ROOM_MS, on_end = "room_time_up", play = true })
    neo.go("study")
    -- (A moment later, once the study is entered, so the second chance begins there.)
    neo.timer.start("room_lost", 100)
end
neo.on("room_lost", function()
    neo.checkpoint("room_start")
    neo.lose("Time's Up. The rival got the patent this time. Toby resets the room for another go.")
end)

-- ── Odile, in the room ──────────────────────────────────────────────────────
neo.conversation("odile_room", {
    with = "odile", start = "hello", sketch = true,
    nodes = {
        hello = {
            say = function()
                if F.a1_trail1_found and not F.odile_saw_photo then
                    F.odile_saw_photo = true
                    return { O("That photograph. May I see it?"), { "narrator", "[She looks at it a long time.]" },
                        O("A.Q. Well. Never mind me. Clock's ticking!") }
                end
                if not F.a1_drawer_open then return { O("That elephant on the desk has a plate under her. Bossy little thing.") } end
                if not F.a1_cabinet_open then return { O("A winding key. Something in here must want winding.") } end
                if not F.a1_shelf_done then return { O("The shelf has a plate too. Old toys, out of order. Like my class.") } end
                return { O("Look at the door. That lock is a toy, too.") }
            end,
        },
    },
})

-- ── P1: the elephant lock ───────────────────────────────────────────────────
neo.scene("poster", {
    title = "Parade poster",
    picture = "pictures/poster.png",
    description = "A faded poster in a frame: THE GRAND PARADE OF HOLLIN TOYS, 1899. A tin elephant leads it, trunk raised high, ears spread forward, tail curled; behind her march a rocking horse, a spinning top and a clockwork soldier.",
    back = "study",
    on_enter = function()
        if not F.k_elephant_pose then
            F.k_elephant_pose = true
            say("The elephant leads: trunk raised high, ears spread forward, tail curled.")
        end
    end,
    places = {},
})

local TRUNK = { "up", "level", "down" }
local EARS = { "flat", "out", "forward" }
local TAIL = { "down", "straight", "curled" }

-- The elephant's moving parts, drawn over the desk's picture.
local function draw_elephant(draw, trunk, ears, tail)
    local brass, tin = "brass", { 120, 136, 160 }
    if trunk == 1 then
        draw.line(878, 317, 924, 252, tin, 25) draw.line(924, 252, 939, 187, tin, 22) draw.circle(932, 180, 14, tin)
    elseif trunk == 2 then
        draw.line(878, 324, 964, 328, tin, 25) draw.line(964, 328, 1014, 317, tin, 22)
    else
        draw.line(878, 331, 892, 414, tin, 25) draw.line(892, 414, 881, 472, tin, 22)
    end
    if ears == 1 then
        draw.circle(791, 302, 36, { 96, 110, 134 })
    elseif ears == 2 then
        draw.circle(759, 288, 50, { 96, 110, 134 })
    else
        draw.circle(827, 245, 54, { 96, 110, 134 }) draw.circle(827, 245, 54, brass, false)
    end
    if tail == 1 then
        draw.line(474, 353, 464, 454, tin, 9)
    elseif tail == 2 then
        draw.line(474, 353, 381, 349, tin, 9)
    else
        draw.line(474, 353, 424, 317, tin, 9) draw.circle(413, 328, 16, tin, false) draw.circle(413, 328, 7, tin, false)
    end
end
L.draw_elephant = draw_elephant

function L.elephant_lock()
    V.el_trunk, V.el_ears, V.el_tail = V.el_trunk or 3, V.el_ears or 1, V.el_tail or 1
    neo.puzzle.custom({
        id = "elephant",
        title = "The elephant lock",
        picture = "pictures/desk-lock.png",
        draw = function(p, draw)
            draw.text("WALK AS SHE WALKS IN THE PARADE", 417, 549, 446, 30, 20, "ink", 0, true)
            draw_elephant(draw, V.el_trunk, V.el_ears, V.el_tail)
            draw.text(neo.text("Trunk: {trunk}.   Ears: {ears}.   Tail: {tail}.",
                { trunk = neo.text(TRUNK[V.el_trunk]), ears = neo.text(EARS[V.el_ears]), tail = neo.text(TAIL[V.el_tail]) }),
                40, 90, 1200, 34, 22, "white", 0, true)
            draw.spot("trunk", 856, 162, 198, 342, function() V.el_trunk = V.el_trunk % 3 + 1 end)
            draw.spot("ears", 694, 180, 162, 180, function() V.el_ears = V.el_ears % 3 + 1 end)
            draw.spot("tail", 352, 270, 144, 216, function() V.el_tail = V.el_tail % 3 + 1 end)
            draw.button("drawer", 520, 619, 240, 48, "Try the drawer", function()
                if V.el_trunk == 1 and V.el_ears == 3 and V.el_tail == 3 then
                    p.solve()
                else
                    neo.sound("sounds/rattle.wav")
                    neo.say("narrator", "[The drawer rattles.]")
                end
            end)
        end,
        on_solve = function()
            F.a1_drawer_open = true
            neo.sound("sounds/click.wav")
            neo.go("desk_open")
        end,
    })
end

neo.scene("desk_open", {
    title = "The elephant lock",
    picture = "pictures/desk-open.png",
    description = "The drawer under the elephant stands open.",
    back = "study",
    places = {
        { id = "drawer", label = "In the drawer", rect = { 514, 540, 252, 108 }, shape = "box",
          when = function() return not F.key_taken end,
          on_click = function()
              F.key_taken = true
              neo.give("room_key")
              say("A winding key, and a card.")
              L.read("doc_script1")
          end },
    },
})

-- ── P2: the songbird and the cabinet ────────────────────────────────────────
-- The post's dots, top to bottom, with their shapes; the song is green, orange, yellow, red, blue.
L.DOTS = {
    { id = "blue", y = 166, mark = "circle" }, { id = "green", y = 220, mark = "square" },
    { id = "yellow", y = 274, mark = "triangle" }, { id = "orange", y = 328, mark = "diamond" },
    { id = "red", y = 382, mark = "star" },
}
local SONG = { 2, 4, 3, 5, 1 }   -- (indexes into L.DOTS)
local DOT_X = 770

neo.scene("songbird", {
    title = "The songbird",
    picture = function()
        if F.a1_bird_sung and not F.a1_trail1_found then return "pictures/songbird-drawer.png" end
        return "pictures/songbird.png"
    end,
    description = "A gilt cage on a tall plinth. Inside, a jeweled songbird perches on a post marked with five enamel dots, one above another: blue at the top, then green, yellow, orange, red. A keyhole sits in the plinth's side.",
    back = "study",
    places = {
        { id = "keyhole", label = "Keyhole", rect = { 683, 518, 72, 72 }, shape = "keypad",
          on_click = function() say("A keyhole in the plinth. I need a key.") end,
          use = { room_key = function() L.sing() end } },
        { id = "bird", label = "Songbird", rect = { 550, 198, 162, 144 }, shape = "item",
          look = "A jeweled songbird, green and cream, with a brass beak. It hasn't sung in years." },
        { id = "post", label = "Post with dots", rect = { 741, 144, 61, 270 }, shape = "panel",
          look = "Five enamel dots, top to bottom: a blue circle, a green square, a yellow triangle, an orange diamond, a red star. High notes at the top, I bet." },
        { id = "base_drawer", label = "Drawer in the base", rect = { 536, 446, 209, 47 }, shape = "box",
          when = function() return F.a1_bird_sung and not F.a1_trail1_found end,
          on_click = function()
              say("A drawer? There's a photo in here. And a card.")
              neo.sound("sounds/camera.wav")
              neo.say("narrator", "[Camera click.]")
              neo.say("toby_ic", "Huh. That drawer's not in my script. What did you find?")
              say("An old photo. \"A.Q., the week before.\" And a card signed J.H.")
              neo.say("toby_ic", "That's not ours. Weird! Keep going, I'll tell Julian.")
              neo.give("ada_photo_orig")
              L.mark("a1_trail1_found")
          end },
    },
})

-- The bird sings its five notes, its beak dipping to each note's dot.
function L.sing()
    neo.puzzle.custom({
        id = "song",
        title = "The songbird sings",
        picture = "pictures/songbird.png",
        leave = false,
        enter = function(p) p.state.t, p.state.note = 0, 0 end,
        tick = function(p, ms)
            local st = p.state
            st.t = st.t + ms
            local n = math.floor(st.t / 700) + 1
            if n ~= st.note and n <= #SONG then
                st.note = n
                neo.sound("sounds/bird" .. (6 - SONG[n]) .. ".wav")
            end
            if st.t > #SONG * 700 + 500 then p.leave() end
        end,
        draw = function(p, draw)
            local n = p.state.note
            if n >= 1 and n <= #SONG then
                local dot = L.DOTS[SONG[n]]
                draw.line(672, 263, DOT_X - 22, dot.y, "gold", 7)
                draw.circle(DOT_X, dot.y, 27, "white", false)
                draw.text(neo.text("Note {n}: {color} {mark}", { n = n, color = neo.text(dot.id), mark = neo.text(dot.mark) }), 40, 612, 1200, 40, 24,
                    "white", 0, true)
            end
        end,
        on_leave = function()
            neo.say("narrator", "[The songbird sings: high, low, middle, lowest, highest.]")
            if not F.a1_bird_sung then
                F.a1_bird_sung = true
                neo.sound("sounds/spring.wav")
                neo.say("narrator", "[A drawer pops out of the songbird's base.]")
            end
        end,
    })
end

neo.scene("cabinet", {
    title = "The glass cabinet",
    description = "A tall glass cabinet with brass edges. Behind the glass sit a rolled drawing and a stuffed owl that glares. Below the doors, five round enamel buttons in a row: red, orange, yellow, green, blue.",
    color = "wood",
    back = "study",
    places = {
        { id = "doors", label = "Glass doors", rect = { 400, 173, 480, 324 }, shape = "cabinet",
          on_click = function()
              if F.a1_cabinet_open and not F.drawing_taken then
                  F.drawing_taken = true
                  neo.give("patent_drawing")
                  return L.read("patent_drawing")
              end
              if F.a1_cabinet_open then return say("Just the owl left. It glares.") end
              say("Locked. A rolled drawing and a stuffed owl behind the glass.")
          end },
        { id = "buttons", label = "Five enamel buttons", rect = { 400, 522, 480, 79 }, shape = "keypad",
          on_click = function()
              if F.a1_cabinet_open then return say("The buttons have done their job.") end
              L.cabinet_buttons()
          end },
    },
})

local BUTTONS = {
    { id = "red", mark = "star" }, { id = "orange", mark = "diamond" }, { id = "yellow", mark = "triangle" },
    { id = "green", mark = "square" }, { id = "blue", mark = "circle" },
}
local CABINET_ANSWER = "green orange yellow red blue"

-- A mark drawn on a button, so that each reads by shape as well as color.
function L.draw_mark(draw, mark, x, y, r)
    local ink = { 30, 30, 36 }
    if mark == "circle" then
        draw.circle(x, y, r, ink, false)
    elseif mark == "square" then
        draw.frame(x - r, y - r, r * 2, r * 2, ink, 5)
    elseif mark == "triangle" then
        draw.line(x, y - r, x + r, y + r, ink, 5) draw.line(x + r, y + r, x - r, y + r, ink, 5) draw.line(x - r, y + r, x, y - r, ink, 5)
    elseif mark == "diamond" then
        draw.line(x, y - r, x + r, y, ink, 5) draw.line(x + r, y, x, y + r, ink, 5)
        draw.line(x, y + r, x - r, y, ink, 5) draw.line(x - r, y, x, y - r, ink, 5)
    else
        for k = 0, 4 do
            local a1, a2 = math.pi * (k * 0.4 - 0.5), math.pi * ((k + 2) * 0.4 - 0.5)
            draw.line(x + r * math.cos(a1), y + r * math.sin(a1), x + r * math.cos(a2), y + r * math.sin(a2), ink, 4)
        end
    end
end

function L.cabinet_buttons()
    neo.puzzle.custom({
        id = "cabinet",
        title = "Five enamel buttons",
        prompt = "Five presses. The buttons pop back after a wrong song.",
        color = { 60, 40, 28 },
        enter = function(p) p.state.pressed = {} end,
        -- (Its answer for the editor's Check solvable: the five presses.)
        solve = function()
            local out = { }
            for id in CABINET_ANSWER:gmatch("%S+") do out[#out + 1] = "click puzzle:" .. id end
            return out
        end,
        draw = function(p, draw)
            for i, b in ipairs(BUTTONS) do
                local x = 200 + (i - 1) * 220
                draw.circle(x, 360, 64, b.id)
                draw.circle(x, 360, 64, "brass", false)
                L.draw_mark(draw, b.mark, x, 360, 25)
                draw.text(b.id, x - 90, 440, 180, 32, 22, "white", 0, false)
                draw.spot(b.id, x - 64, 296, 128, 128, function()
                    neo.sound("sounds/button.wav")
                    local pressed = p.state.pressed
                    pressed[#pressed + 1] = b.id
                    if #pressed < 5 then return end
                    if table.concat(pressed, " ") == CABINET_ANSWER then
                        p.solve()
                    else
                        p.state.pressed = {}
                        neo.sound("sounds/buzz.wav")
                        neo.say("narrator", "[Buzz.]")
                    end
                end)
            end
            for i = 1, #p.state.pressed do draw.circle(520 + i * 40, 540, 11, "white") end
        end,
        on_solve = function()
            F.a1_cabinet_open = true
            neo.sound("sounds/click.wav")
            neo.say("narrator", "[The glass doors click open.]")
        end,
    })
end

-- ── P3: the toy shelf ───────────────────────────────────────────────────────
local TOYS = {
    elephant = { label = "Tin elephant", color = "steel", look = "Tin elephant on wheels. Stamped under it: 1889." },
    horse = { label = "Rocking horse", color = "wood", look = "A rocking horse with a real horsehair mane. 1895." },
    top = { label = "Spinning top", color = "plum", look = "A spinning top painted with stars. 1902." },
    soldier = { label = "Clockwork soldier", color = "red", look = "A clockwork soldier. 1911." },
}
local SHELF_START = { "soldier", "top", "elephant", "horse" }
local SHELF_DONE = { "elephant", "horse", "top", "soldier" }

local function toy_look(id)
    say(TOYS[id].look)
    if id == "soldier" and not F.a1_cam_found then
        say("Something's rattling inside him.")
        neo.sound("sounds/clink.wav")
        neo.say("narrator", "[Something small drops out.]")
        say("A brass cam, wrapped in a note. \"For the Clerk's feet.\"")
        neo.sound("sounds/camera.wav")
        neo.give("cam_orig")
        L.mark("a1_cam_found")
        neo.say("toby_ic", "That's... also not ours. This room's haunted! Kidding. Probably.")
    end
end

local shelf_places = {
    { id = "plate", label = "Brass plate", rect = { 500, 173, 280, 72 }, shape = "sign",
      look = "OLDEST ON THE LEFT, AS THEY WERE BORN." },
    { id = "arrange", label = "Rearrange the toys", rect = { 480, 540, 320, 65 }, shape = "panel",
      when = function() return not F.a1_shelf_done end,
      on_click = function() L.toy_shelf() end },
    { id = "shelf_drawer", label = "Shelf drawer", rect = { 540, 540, 200, 65 }, shape = "box",
      when = function() return F.a1_shelf_done and not F.crank_taken end,
      on_click = function()
          F.crank_taken = true
          neo.give("crank")
          say("A crank handle.")
      end },
}
for slot = 1, 4 do
    for _, set in ipairs({ { SHELF_START, false }, { SHELF_DONE, true } }) do
        local id = set[1][slot]
        shelf_places[#shelf_places + 1] = {
            id = id .. (set[2] and "_done" or ""), label = TOYS[id].label, rect = { 120 + (slot - 1) * 270, 306, 220, 180 },
            shape = "box", color = TOYS[id].color,
            when = function() return (F.a1_shelf_done and true or false) == set[2] end,
            on_click = function() toy_look(id) end,
        }
    end
end

neo.scene("shelf", {
    title = "The toy shelf",
    description = "A long oak shelf with four marked places and a brass plate: OLDEST ON THE LEFT, AS THEY WERE BORN. On it, out of order, stand a clockwork soldier, a spinning top, a tin elephant on wheels and a rocking horse.",
    color = "sand",
    back = "study",
    places = shelf_places,
})

function L.toy_shelf()
    local pieces = {}
    for _, id in ipairs(SHELF_DONE) do pieces[#pieces + 1] = { id = id, label = TOYS[id].label, shape = "box", color = TOYS[id].color } end
    neo.puzzle.order({
        id = "shelf",
        title = "The toy shelf",
        prompt = "Oldest on the left, as they were born. Click a toy, then another, to swap them.",
        color = { 70, 52, 36 },
        pieces = pieces,
        start = { 4, 3, 1, 2 },
        answer = SHELF_DONE,
        on_solve = function()
            F.a1_shelf_done = true
            neo.sound("sounds/click.wav")
            neo.say("narrator", "[A little drawer slides out under the shelf.]")
        end,
    })
end

-- ── P4: the jack lock ───────────────────────────────────────────────────────
neo.scene("exitdoor", {
    title = "The jack lock",
    description = "The study door is iron-banded oak. Its lock is a jack-in-the-box with a crank socket on its side and four brass number dials on its front, each marked with a tiny toy: elephant, horse, top, soldier.",
    color = "brick",
    back = "study",
    places = {
        { id = "lid", label = "Lid", rect = { 460, 173, 320, 47 }, shape = "panel",
          look = "The jack's lid. Something's coiled up in there, waiting." },
        { id = "dials", label = "Jack-in-the-box: four dials", rect = { 460, 227, 320, 306 }, shape = "box", color = "red",
          on_click = function() L.jack_lock() end,
          use = { crank = function() L.fit_crank() end } },
        { id = "socket", label = "Crank socket", rect = { 800, 342, 140, 90 }, shape = "panel",
          on_click = function()
              if F.crank_fitted then return say("The crank's in. Now the dials.") end
              say("A socket for a crank.")
          end,
          use = { crank = function() L.fit_crank() end } },
    },
})

function L.fit_crank()
    F.crank_fitted = true
    neo.take("crank")
    neo.sound("sounds/click.wav")
    say("The crank fits the socket.")
end

function L.jack_lock()
    local def
    def = {
        id = "jack",
        title = "The jack lock",
        prompt = "Four dials, left to right: elephant, horse, top, soldier.",
        color = { 80, 30, 26 },
        length = 4,
        try_label = "Turn the crank",
        answer = function(text)
            if not F.crank_fitted then
                def.wrong_text = "There's nothing to turn. The socket needs a crank."
                return false
            end
            def.wrong_text = "[A sad little boing.]"
            if text ~= "9521" then neo.sound("sounds/boing.wav") end
            return text == "9521"
        end,
        on_solve = function() L.escape() end,
    }
    neo.puzzle.code(def)
end

function L.escape()
    local left = neo.countdown.left() or L.ROOM_MS
    V.a1_time_left = left
    neo.countdown.stop()
    L.mark("a1_escaped")
    neo.sound("sounds/pop.wav")
    neo.say("narrator", "[Pop! A jack springs out holding a key.]")
    neo.talk("escaped")
end
neo.conversation("escaped", {
    with = "toby_ic", start = "free", sketch = false,
    nodes = { free = { say = { I("You did it! Free! Come on out, inventors!") } } },
    on_end = function() L.begin("debrief") end,
})

-- ── the debrief, Monday evening ─────────────────────────────────────────────
function L.time_text(ms)
    local s = math.ceil((ms or 0) / 1000)
    return string.format("%d:%02d", math.floor(s / 60), s % 60)
end

neo.conversation("debrief", {
    with = "toby", start = "score",
    nodes = {
        score = {
            say = function()
                local hints = V.a1_hints_used or 0
                return {
                    T(neo.text(hints == 1 and "{time} left and {hints} hint! A new record. Also the only record." or
                        "{time} left and {hints} hints! A new record. Also the only record.", { time = L.time_text(V.a1_time_left), hints = hints })),
                    J("Well done. Now, Toby says you found some things?"),
                    M("An old photo and a card in the songbird. A brass cam in the soldier."),
                    J("Archive bits that got mixed in with the props. My mistake. I'll take those."),
                    { "narrator", "[Margo hands them over.]" },
                    M("(Good thing I photographed everything.)"),
                    O("Mr. Crake, could I look at that photograph again?"),
                    J("Another time. They're fragile. Excuse me."),
                    { "narrator", "[Julian leaves.]" },
                    B("Beatrice Oakes, Larkmoor Trust. You're Edmund Ashby's granddaughter?"),
                    M("Guilty. He's writing the room up for his book."),
                    B("Then stay the week. Film the house, help with the launch. We need the publicity."),
                }
            end,
            run = function()
                for _, item in ipairs({ "ada_photo_orig", "cam_orig", "room_key", "patent_drawing", "crank" }) do neo.take(item) end
            end,
            replies = {
                { "I'd love to.", go = "stay" },
            },
        },
        stay = {
            say = { B("Good. The guest room's at the top of the stairs. Breakfast is at eight."),
                O("I'm at the inn in the village, dear. I'll be back for the launch. And before."),
                T("Here's your phone back!") },
            run = function()
                neo.give("phone")
                neo.journal.add("j04", neo.text("We escaped with {time} left and {hints} hints. Julian took back the photo and the cam. I have my pictures.",
                    { time = L.time_text(V.a1_time_left), hints = V.a1_hints_used or 0 }))
            end,
        },
    },
    on_end = function() L.begin("night1") end,
})
