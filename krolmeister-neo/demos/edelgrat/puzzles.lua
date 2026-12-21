-- Part of the Krolmeister Project (2019-2026). MIT license.
-- The Sealed Floor: the puzzles, built on NEO's custom puzzle: the founder's route-code locks
-- (P2, P3), the roof route (P4), the drive gear (P5), the re-enactment board (P6) and the final evidence.

local F = neo.flag
local TILE, TILE_EDGE, ENGRAVE = { 214, 182, 100 }, { 142, 111, 42 }, { 90, 66, 30 }

-- ── route-code locks: tiles turning through her seven marks ─────────────────
local function route_lock(def)
    neo.puzzle.custom({
        id = def.id, title = def.title, prompt = def.prompt, picture = def.picture, color = def.color, hints = def.hints,
        enter = function(p)
            p.state.tiles = {}
            for i = 1, #def.answer do p.state.tiles[i] = 1 end
        end,
        -- (Its answer for the editor's Check solvable: each tile turned on to its mark, then the handle.)
        solve = function(p)
            local out, at = {}, {}
            for i, m in ipairs(E.MARKS) do at[m] = i end
            for i, want in ipairs(def.answer) do
                local turns = (at[want] - p.state.tiles[i]) % #E.MARKS
                for _ = 1, turns do out[#out + 1] = "click puzzle:tile:" .. i end
            end
            out[#out + 1] = "click puzzle:handle"
            return out
        end,
        draw = function(p, d)
            if def.panel then d.fill(def.panel[1], def.panel[2], def.panel[3], def.panel[4], { 200, 162, 74 }) end
            for i = 1, #def.answer do
                local x, y, s = def.x + (i - 1) * def.step, def.y, def.size
                d.fill(x, y, s, s, TILE)
                d.frame(x, y, s, s, TILE_EDGE, 2)
                E.draw_mark(d, E.MARKS[p.state.tiles[i]], x, y, s, ENGRAVE, TILE)
                d.spot("tile:" .. i, x, y, s, s, function()
                    p.state.tiles[i] = p.state.tiles[i] % #E.MARKS + 1
                    neo.sound("sounds/tiles.wav")
                end)
            end
            d.button("handle", def.handle[1], def.handle[2], 200, 40, def.try_label, function()
                local right, entered = true, {}
                for i, want in ipairs(def.answer) do
                    entered[i] = E.MARKS[p.state.tiles[i]]
                    if entered[i] ~= want then right = false end
                end
                if right then
                    p.solve()
                    return
                end
                E.sfx("tiles", "The tiles snap back.")
                E.thinks(def.wrong_text)
                if def.on_wrong then def.on_wrong(entered) end
                for i = 1, #def.answer do p.state.tiles[i] = 1 end
            end)
        end,
        on_solve = def.on_solve,
        on_leave = function() E.check() end,
    })
end

-- P2: the sealed door. "Straight up from the church. Water at Sennalp. Right at the split boulder. Hands on the
-- Steps. Rest at the hut. Straight along the ridge to the top."
function E.door_puzzle()
    route_lock({
        id = "door", title = "The sealed door", picture = "pictures/landing3.png",
        prompt = "\"My door opens to whoever can read the way up the Grat as I marked it.\" Click a tile to turn it.",
        answer = { "bar", "ring", "hook-right", "double", "dot", "bar" },
        x = 486, y = 336, step = 56, size = 48, panel = { 470, 300, 340, 120 },
        handle = { 540, 450 }, try_label = "Try the handle",
        wrong_text = "The handle won't turn. The tiles click back.",
        hints = {
            "Well, when I'm stuck I go back to the words. The will says \"as I marked it.\" Her marks are in her notebook.",
            "\"Up the Grat\" gives six steps. Turn each step into one of her marks, in order.",
            "Straight, water, right, hands, rest, straight. And the map's second mark is her father's, not hers.",
        },
        on_wrong = function(entered)
            local map = { "bar", "hook-left", "hook-right", "double", "dot", "bar" }
            if table.concat(entered, ",") == table.concat(map, ",") and not F.p2_map_line then
                F.p2_map_line = true
                neo.say("paula", "Edmund told you something about that map, didn't he?")
            end
        end,
        on_solve = function()
            E.sfx("door", "The bolt slides.")
            neo.say("paula", "Oh. Oh, she'd have liked that it was you.")
            F.a2_door_open = true
            neo.var.act = 2
            neo.tasks.done("t4")
            neo.tasks.add("t5", "Read the founder's floor.")
            neo.go("f3_hall")
        end,
    })
end

-- P3: the archive cupboard. "The way I came home the day he left": left at the chapel, water at the frozen trough,
-- straight through the larches, rest at the hut.
function E.archive_puzzle()
    route_lock({
        id = "archive", title = "The archive cupboard", color = { 58, 48, 38 },
        prompt = "Four brass tiles. Engraved above them: \"The way I came home the day he left.\"",
        answer = { "hook-left", "ring", "bar", "dot" },
        x = 400, y = 240, step = 130, size = 96, panel = { 380, 220, 520, 136 },
        handle = { 540, 420 }, try_label = "Try the door",
        wrong_text = "The door stays shut. The tiles click back.",
        hints = {
            "\"The day he left.\" Who left, and when? The timeline wall has dates.",
            "Her card for 21 January, in the AFTER column, describes her walk home by the Sonnmatt.",
            "Left, water, straight, rest.",
        },
        on_solve = function()
            E.sfx("door")
            F.a2_archive_open = true
            neo.tasks.done("t6")
            E.thinks("It opens. Photographs, a folded note, and a brass button.")
        end,
    })
end

-- ── P4: the roof route ──────────────────────────────────────────────────────
local NODES = {
    A = { x = 160, y = 600, mark = "a bar: straight on", ways = { straight = "B" } },
    B = { x = 360, y = 520, mark = "a hook to the right", ways = { right = "C" } },
    C = { x = 560, y = 420, mark = "two chimneys: the left one a cross, the one straight ahead two bars, with rungs",
          ways = { straight = "D", left = "fall" } },
    D = { x = 760, y = 300, mark = "a dot on her old weather box: rest", ways = { straight = "E" } },
    E = { x = 960, y = 220, mark = "a hook to the left", ways = { left = "H" } },
    H = { x = 1100, y = 140, mark = "the hatch's iron wheel", ways = {} },
}

function E.roof_puzzle()
    neo.puzzle.custom({
        id = "roof", title = "The roof", picture = "pictures/roof.png", leave = false,
        prompt = "Read the mark on the chimney ahead, then choose a way.",
        hints = {
            "Her marks are painted on the chimneys. Read each one before you move.",
            "A cross is danger. A dot means rest: stop and let the weather pass.",
            "Straight, right, the ladder, wait for the gust, straight, left. Then the wheel.",
        },
        enter = function(p) p.state.node = "A" end,
        tick = function(p, ms)
            local st = p.state
            if st.falling then
                neo.lose("The trail went cold. By the time we were back inside, the top floor was dark and whoever had been there was gone.")
                return
            end
            if st.node ~= "D" or st.gust == "passed" then return end
            st.t = (st.t or 0) + ms
            if st.gust == nil and st.t >= 1000 then
                st.gust, st.t = "blowing", 0
                E.sfx("gust", "The wind rises to a roar.")
            elseif st.gust == "blowing" and st.t >= 4000 then
                st.gust = "passed"
                neo.say("narrator", "[The gust passes.]")
            end
        end,
        draw = function(p, d)
            local st = p.state
            local n = NODES[st.node]
            if st.gust == "blowing" then
                d.picture("pictures/roof_gust.png", (math.floor((st.t or 0) / 60) % 2 == 0) and 6 or -6, 0, 1280, 720)
            end
            d.circle(n.x, n.y, 22, { 236, 140, 60 }, true)
            d.circle(n.x, n.y - 30, 10, { 236, 200, 170 }, true)
            local function move(way)
                if st.falling then return end
                local to = n.ways[way]
                if st.node == "D" and st.gust ~= "passed" then
                    if st.gust == "blowing" then
                        to = "fall"
                    else
                        E.thinks("The dot says rest. Wait.")
                        return
                    end
                end
                if not to then
                    E.thinks("Nothing that way but the edge.")
                    return
                end
                if to == "fall" then
                    st.falling = true
                    E.sfx("slide", "Snow thunders off the roof.")
                    neo.say("player", "Jonas!")
                    neo.say("jonas", "Hold on! I've got you! I've got you.")
                    return
                end
                st.node, st.t, st.gust = to, 0, nil
                if to == "D" then
                    E.thinks("A dot. Rest. ...Here it comes.")
                end
            end
            if st.node == "H" then
                d.button("wheel", 980, 660, 260, 44, "Turn the hatch wheel", function()
                    E.sfx("door")
                    p.solve()
                end)
            else
                d.button("left", 360, 660, 160, 44, "Left", function() move("left") end)
                d.button("straight", 540, 660, 160, 44, "Straight on", function() move("straight") end)
                d.button("right", 720, 660, 160, 44, "Right", function() move("right") end)
                d.button("read", 900, 660, 200, 44, "Read the mark", function() E.thinks("The mark here: " .. n.mark .. ".") end)
            end
            if st.node == "A" then
                d.button("down", 40, 660, 260, 44, "Back down the stair", function()
                    p.leave()
                    neo.go("terrace")
                end)
            end
        end,
        on_solve = function()
            F.a2_roof_done = true
            neo.tasks.done("t6b")
            neo.go("f3_darkroom")
            E.sfx("door", "A door bangs, far below.")
            E.thinks("Footsteps. Running down the service stair. Gone.")
        end,
    })
end

-- ── P5: the drive gear ──────────────────────────────────────────────────────
local GEARS = {
    { x = 260, y = 380, r = 60, teeth = 8, before = 5 },
    { x = 450, y = 380, r = 90, teeth = 12, before = 9 },
    { x = 780, y = 380, r = 180, teeth = 24, before = 21, blue = { 13, 20 } },
}
local function gear_away(g, net) return (g.before - net) % g.teeth end

function E.gear_puzzle()
    neo.puzzle.custom({
        id = "gear", title = "The governor", picture = "pictures/gear_backdrop.png",
        prompt = "Each crank click moves every gear one tooth. All three white marks on top, together; then the run lever.",
        hints = {
            "Count how far each white mark is from the top.",
            "The wheel's mark is only three teeth past the top going the other way. What about the others?",
            "Crank back three clicks.",
        },
        enter = function(p) p.state.net = 0 end,
        draw = function(p, d)
            local net = p.state.net
            local aligned = true
            for _, g in ipairs(GEARS) do
                local away = gear_away(g, net)
                if away ~= 0 then aligned = false end
                local turn = (g.before - away) / g.teeth * 2 * math.pi
                for t = 0, g.teeth - 1 do
                    local a = t / g.teeth * 2 * math.pi + turn
                    local blue = g.blue and t >= g.blue[1] and t <= g.blue[2]
                    d.line(g.x + (g.r - 6) * math.sin(a), g.y - (g.r - 6) * math.cos(a), g.x + (g.r + 10) * math.sin(a), g.y - (g.r + 10) * math.cos(a),
                        blue and { 60, 110, 190 } or { 130, 136, 146 }, math.max(8, math.floor(g.r * 2 * math.pi / g.teeth / 2.2)))
                end
                d.circle(g.x, g.y, g.r, { 70, 74, 82 }, true)
                d.circle(g.x, g.y, math.floor(g.r * 0.25 + 6), { 50, 52, 58 }, true)
                local m = -away / g.teeth * 2 * math.pi
                d.circle(g.x + (g.r - 14) * math.sin(m), g.y - (g.r - 14) * math.cos(m), 9, { 245, 245, 240 }, true)
                d.fill(g.x - 2, g.y - g.r - 34, 4, 16, { 245, 245, 240 })
                d.text("TOP", g.x - 30, g.y - g.r - 58, 60, 20, 14, { 245, 245, 240 }, 0, true)
            end
            d.text(tostring(net), 1070, 460, 100, 40, 26, { 242, 200, 107 }, 0, true)
            d.circle(1180, 200, 26, aligned and { 242, 200, 107 } or { 90, 90, 90 }, true)
            d.spot("back", 1040, 520, 80, 80, function()
                p.state.net = net - 1
                neo.sound("sounds/crank.wav")
            end)
            d.spot("forward", 1120, 520, 80, 80, function()
                p.state.net = net + 1
                neo.sound("sounds/crank.wav")
            end)
            d.spot("lever", 1150, 290, 60, 170, function()
                if aligned then
                    p.solve()
                else
                    E.sfx("clunk", "Clunk. The governor trips.")
                    neo.say("jonas", "Clunk. That's the governor saying no. I'll reset it. Try again.")
                end
            end)
        end,
        on_solve = function() E.car_fixed() end,
        on_leave = function() E.check() end,
    })
end

-- ── P6: the re-enactment board ──────────────────────────────────────────────
local SLOTS = {
    { "22:40", "Bell 21. F. up with milk and brandy." }, { "23:00", "Hr W. to the smoking room. Chit signed." },
    { "23:10", "Bell 21: the other flag. No order." }, { "23:15", "Mrs A. (22): rats in the wall." },
    { "23:20", "Telegram. Anton: Hr W. stepped out." }, { "23:32", "Hr W. back. Took the telegram." },
    { "00:40", "Alarm from 21." }, { "06:00", "Dumbwaiter at the top." },
}
local QUESTIONS = {
    { ask = "How did the necklace leave a bolted room?", options = { "Felix's passkey", "The laundry chute", "The dumbwaiter", "The window" },
      right = 3, needs = function() return F.a3_red_seen and F.a3_dial_3 end,
      not_yet = "I can't prove that yet. Where does the cage stop, and what does the board show?",
      wrong = { "Felix was at the desk with Maren from 22:50.", "The chute's a hand's width, and it runs on the stair, not in the suite.",
                nil, "Second floor, in a blizzard, and the windows were frozen." } },
    { ask = "Who sent it?", options = { "Cordelia", "Aurelius", "Felix", "Maren" }, right = 1,
      say = "The door was bolted with her inside; Aurelius was in the smoking room at 23:10.",
      wrong = { nil, "Aurelius was in the smoking room at 23:10.", "Felix was at the desk with Maren from 22:50.", "Maren was at the desk all night. She wrote it down." } },
    { ask = "Who took it out at the top?", options = { "Aurelius", "Cordelia", "Felix", "Anton" }, right = 1,
      needs = function() return F.a3_timed end,
      not_yet = "I can't prove that yet. Could he get up there and back in time?",
      say = "He was missing 23:15 to 23:32. Six minutes up, five down, five to hide it.",
      wrong = { nil, "She bolted the door behind him. She never left the suite.", "At the desk.", "He answered the tube at 23:20." } },
    { ask = "Where did he hide it?", options = { "In the shaft", "Down the laundry chute", "The linen room window seat", "On the roof" }, right = 3,
      needs = function() return F.a3_seat_compared end,
      not_yet = "I can't prove that yet. Her 06:10 photograph: what did the linen room look like?",
      wrong = { "The cage sleeps in that shaft every night. A hundred years, and nobody found it there.",
                "The chute runs on the stair, and towels go down it every day.", nil,
                "In a blizzard? He was back in seventeen minutes, dry enough to take a telegram." } },
}

function E.board_puzzle()
    neo.puzzle.custom({
        id = "board", picture = "pictures/timeline.png",
        hints = {
            "Her margin says \"the other flag.\" What else rang from 21?",
            "Send something up from the suite and see where it stops, then time Aurelius's walk from the smoking room.",
            "Dumbwaiter; Cordelia sent it; Aurelius took it; compare her 06:10 photo with the window seat.",
        },
        draw = function(p, d)
            d.fill(20, 8, 1240, 662, { 20, 18, 16, 230 })
            d.text("The storm night, 9 January 1926", 40, 16, 1200, 30, 22, { 245, 240, 225 }, 0, true)
            for i, s in ipairs(SLOTS) do
                local x = 40 + (i - 1) * 152
                d.fill(x, 56, 140, 90, { 239, 230, 207 })
                d.frame(x, 56, 140, 90, { 184, 50, 43 }, 2)
                d.text(s[1], x + 6, 60, 128, 22, 16, { 184, 50, 43 }, -1, true)
                if F.doc_register then d.text(s[2], x + 6, 82, 128, 60, 12, { 42, 38, 34 }) end
            end
            if not F.doc_register then d.text("(The slots fill from her margin notes, once I've read the register.)", 40, 152, 1200, 24, 14, { 220, 210, 190 }) end
            for q, Q in ipairs(QUESTIONS) do
                local y = 184 + (q - 1) * 112
                local done = F["board_q" .. q]
                d.text(q .. ". " .. Q.ask, 50, y, 1100, 26, 18, done and { 140, 210, 140 } or { 245, 240, 225 }, -1, true)
                if done then
                    d.text(Q.options[Q.right] .. ".", 70, y + 36, 1100, 26, 17, { 140, 210, 140 }, -1, true)
                else
                    for k, opt in ipairs(Q.options) do
                        d.button("q" .. q .. ":" .. k, 50 + (k - 1) * 300, y + 34, 280, 42, opt, function()
                            if k ~= Q.right then
                                neo.say("player", Q.wrong[k])
                            elseif Q.needs and not Q.needs() then
                                neo.say("player", Q.not_yet)
                            else
                                F["board_q" .. q] = true
                                if Q.say then neo.say("player", Q.say) end
                                if E.all("board_q1", "board_q2", "board_q3", "board_q4") then p.solve() end
                            end
                        end)
                    end
                end
            end
        end,
        on_solve = function() E.reenact_done() end,
        on_leave = function() E.check() end,
    })
end

-- ── the final confrontation: evidence shown to Sergeant Moser ───────────────
local EVIDENCE = {
    { "ph_poker", "Photo: the poker in the gear" }, { "ph_poker_hook", "Photo: Suite 21's empty hook" },
    { "ph_prints", "Photo: boot prints on the outer stair" }, { "ph_portrait", "Photo: the founder's portrait" },
    { "pearl_earring", "The pearl earring", item = true }, { "button_maren", "The brass button", item = true },
    { "necklace", "The Glacier Necklace", item = true }, { "rec_fire", "Recording: the fire" },
    { "doc_plates", "The glass plates" }, { "doc_register", "Her register margins" }, { "doc_letters", "Felix's letters" },
    { "doc_will", "The will" }, { "doc_affair", "Dr. Vogt's book" },
}
local FINAL = {
    { ask = "Who wrecked the car?", right = "ph_poker_hook",
      say = "The poker in the gear came off a fireplace set. Suite 21's hook is empty. Celeste's suite." },
    { ask = "Someone was on the sealed floor last night.", right = "pearl_earring",
      say = "She lost this up there. You're wearing its twin, Ms. Marlow." },
    { ask = "And today?", right = "rec_fire",
      say = "My camera was on the sill. She burned the founder's papers and locked me in with the smoke." },
    { ask = "Why would she?", right = "doc_plates",
      say = "Because the founder copied them. Aurelius Wexham's letter, asking for \"a small item\" from the linen floor. On paper with this crest: a star over a wave. Her ring." },
}

function E.final_board()
    neo.puzzle.custom({
        id = "final", title = "Show Sergeant Moser",
        color = { 40, 34, 44 },
        hints = {
            "She'll want proof for each question. Think of what you photographed, found, recorded and read.",
            "The suite's hook, the earring from the floor, the camera on the sill, the founder's glass plates.",
            "Suite 21's empty hook; the pearl earring; the recording of the fire; the glass plates.",
        },
        enter = function(p) p.state.q = p.state.q or 1 end,
        draw = function(p, d)
            local q = 1
            while F["end_q" .. q] do q = q + 1 end
            local Q = FINAL[q]
            if not Q then return end
            d.text("Sgt. Moser: " .. Q.ask, 60, 70, 1160, 30, 20, { 140, 220, 210 }, -1, true)
            local n = 0
            for _, e in ipairs(EVIDENCE) do
                local have = e.item and neo.has(e[1]) or (not e.item and F[e[1]])
                if have then
                    local x, y = 60 + (n % 3) * 400, 130 + math.floor(n / 3) * 60
                    d.button("ev:" .. e[1], x, y, 380, 48, e[2], function()
                        if e[1] == Q.right then
                            F["end_q" .. q] = true
                            neo.say("player", Q.say)
                            if q == #FINAL then
                                neo.say("celeste", "It was ours. It was always ours.")
                                neo.say("moser", "It was the insurer's, ma'am, since March 1926. Coat, please. The car's waiting.")
                                p.solve()
                            end
                        elseif q == 1 and e[1] == "ph_poker" then
                            neo.say("moser", "That's the poker. Whose poker, though?")
                        else
                            neo.say("moser", "That doesn't prove it.")
                        end
                    end)
                    n = n + 1
                end
            end
        end,
        on_solve = function() neo.talk("ending") end,
        on_leave = function() E.check() end,
    })
end
