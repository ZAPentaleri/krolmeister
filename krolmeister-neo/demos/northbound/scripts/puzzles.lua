-- Part of the Krolmeister Project (2019-2026).
-- The Northbound Mail: the puzzles aboard. Signal flags with the Skua (P3), the radio room receiver and the dealer's
-- case (P4), the Kvalhamn mail (P6) and the approach chart (P7). The clock does not run while a puzzle is open.

local function say(t) neo.say("player", t) end
local INK, PAPER = { 40, 34, 28 }, { 236, 228, 206 }

-- ── P3: signal flags with the Skua ──────────────────────────────────────────
NB.SKUA = {
    { show = { "good", "voyage" }, answer = { "thanks", "good", "voyage" },
      read = "White with a blue square, then blue-and-white stripes." },
    { show = { "mail", "query" }, answer = { "no", "mail" }, read = "Red with a white disc, and a red pennant." },
}
local WORD = {}
for _, f in ipairs(NB.FLAGS) do WORD[f[1]] = f[2] end

local function flags_solved(p, by_eskil)
    p.solve()
    neo.flag.f_flags_done = true
    neo.tasks.done("flags")
    neo.var.eskil_trust = by_eskil and 1 or 2
    neo.journal.add("d3_skua", "The Skua passed: we returned her greeting and answered her question with the old flags.")
    neo.timer.start("nb_after_flags", 400, nil, { play = true })
end
neo.on("nb_after_flags", function()
    if neo.busy() then return neo.timer.start("nb_after_flags", 400, nil, { play = true }) end
    neo.talk("d3_eskil_after")
end)

function NB.flags()
    neo.puzzle.custom({
        id = "flags", title = "Flags for the Skua", color = { 52, 86, 110 },
        offer_after = 3, levels = { deckhand = { offer_after = 2 } },
        hints = {
            "Look at the Skua's hoist and read their flags on the card.",
            "A greeting is returned with THANK YOU first. A question is answered YES or NO, then what it's about.",
            "First hoist: THANK YOU, GOOD, VOYAGE. Second: NO, MAIL.",
        },
        enter = function(p)
            p.state.stage, p.state.line, p.state.wrong = 1, {}, 0
            say(NB.SKUA[1].read)
        end,
        -- (Its answer for the editor's Check solvable: each of the Skua's hoists answered in turn.)
        solve = function(p)
            local out, st = {}, p.state
            if #st.line > 0 then out[#out + 1] = "click puzzle:clear" end
            for stage = st.stage, #NB.SKUA do
                for _, id in ipairs(NB.SKUA[stage].answer) do out[#out + 1] = "click puzzle:flag:" .. id end
                out[#out + 1] = "click puzzle:hoist"
            end
            return out
        end,
        draw = function(p, d)
            local st = p.state
            local skua = NB.SKUA[st.stage]
            -- (The flag locker.)
            d.text("Flag locker", 30, 70, 600, 28, 20, "white", -1, true)
            for i, f in ipairs(NB.FLAGS) do
                local c, r = (i - 1) % 4, math.floor((i - 1) / 4)
                local x, y = 30 + c * 156, 110 + r * 124
                NB.draw_flag(d, f[1], x + 18, y, 120, 80)
                d.text(f[2], x, y + 84, 156, 24, 16, "white", 0, true)
                d.spot("flag:" .. f[1], x, y, 156, 112, function()
                    if #st.line < 3 then st.line[#st.line + 1] = f[1] end
                end)
            end
            d.text("Return a greeting with THANK YOU, then the greeting. Answer a question with YES or NO, then its subject.",
                30, 490, 620, 80, 18, PAPER, -1, false)
            -- (The Skua's hoist, through the binoculars.)
            d.fill(700, 70, 260, 300, { 200, 214, 222 })
            d.circle(768, 220, 64, { 220, 230, 236 }, true)
            d.circle(892, 220, 64, { 220, 230, 236 }, true)
            d.text("The Skua", 700, 76, 260, 28, 20, INK, 0, true)
            for i, id in ipairs(skua.show) do
                if id == "query" then
                    NB.draw_flag(d, id, 800, 130 + (i - 1) * 100, 60, 80)
                else
                    NB.draw_flag(d, id, 770, 130 + (i - 1) * 100, 120, 80)
                end
            end
            -- (Margo's halyard.)
            d.text("Your halyard", 1000, 70, 240, 28, 20, "white", 0, true)
            d.line(1120, 106, 1120, 420, PAPER, 3)
            for i = 1, 3 do
                local y = 120 + (i - 1) * 100
                if st.line[i] then NB.draw_flag(d, st.line[i], 1060, y, 120, 80) else d.frame(1060, y, 120, 80, { 140, 150, 170 }, 1) end
            end
            d.button("hoist", 700, 430, 160, 52, "Hoist", function() NB.hoist(p) end)
            d.button("clear", 880, 430, 140, 52, "Clear", function() st.line = {} end)
            if st.wrong >= p.def.offer_after then
                d.button("eskil", 700, 530, 300, 52, "Let Eskil do it", function()
                    neo.say("eskil", "Watch. Like that. Done.")
                    neo.sound("sounds/whistle.wav", { loops = 2 })
                    flags_solved(p, true)
                end)
            end
        end,
    })
end

function NB.hoist(p)
    local offer = p.def.offer_after
    local st = p.state
    local want = NB.SKUA[st.stage].answer
    local right = #st.line == #want
    for i, id in ipairs(want) do if st.line[i] ~= id then right = false end end
    st.line = {}
    if not right then
        st.wrong = st.wrong + 1
        neo.say("eskil", "They're looking at each other on the Skua. That's bad.")
        if st.wrong == offer then neo.say("eskil", "Want me to do it? No shame.") end
        return
    end
    if st.stage == 1 then
        st.stage, st.wrong = 2, 0
        neo.say("eskil", "Good. Now they're asking something.")
        if not neo.flag.k_no_mail then
            neo.say("eskil", "Remember, we've got no southbound mail this trip.")
            NB.know("k_no_mail")
        end
        say(NB.SKUA[2].read)
        return
    end
    neo.sound("sounds/whistle.wav", { loops = 2 })
    neo.say("narrator", "Two short blasts from the Skua.")
    neo.say("officer", "Nicely done, passenger.")
    flags_solved(p, false)
end

-- ── P4a: the radio room receiver, night 3 ───────────────────────────────────
-- The Tuning dial finds Kalvoy Radio's carrier (channel 4); the voice on it comes up as the station comes in (the
-- band `voice`, heard by the tuning, sets the voice wave's height), and the Clarifier lines the voice up. "Write it
-- down" judges it: the carrier exact, the voice within the level's tolerance.
NB.KALVOY = {
    "Aurora, Aurora, this is Kalvoy Radio. A message for Mr. Vestby, cabin 235.",
    "Search continues? Plate intact? Advise. Case code reset to the rescue year. Message ends.",
}
NB.KALVOY_CHANNEL, NB.KALVOY_CLEAR = 4, 150

function NB.receiver()
    if neo.flag["solved.receiver"] then return say("\"Case code reset to the rescue year.\" That's all Kalvoy had for him.") end
    if neo.var.act ~= 3 or neo.var.phase ~= "night" then
        return say("Weather from the coast stations, and a lot of static. Nobody's calling the Aurora.")
    end
    neo.puzzle.signal_align({
        id = "receiver", title = "The receiver", picture = "pictures/c_receiver.png",
        prompt = "Find the station on the Tuning dial, then bring the voice clear with the Clarifier.",
        check = "try", try_label = "Write it down",
        wrong_text = "Static, and a voice under it. Not clear enough to write down.",
        tolerance = 95, levels = { deckhand = { tolerance = 75 } },
        x = 60, y = 100, w = 760, h = 300,
        waves = {
            { shape = "sine", amp = 2, freq = 1, phase = 0, target = { freq = NB.KALVOY_CHANNEL }, color = "green" },
            { shape = "points", points = { 0.2, 1, 0.4, -0.3, -1, -0.5, 0.3, -0.2 }, amp = 2, freq = 3, phase = 0,
              target = { phase = NB.KALVOY_CLEAR }, color = "gold", from = { part = "voice", name = "heard" } },
        },
        controls = {
            { wave = 1, param = "freq", form = "dial", label = "Tuning", x = 180, y = 490, w = 90, h = 90 },
            { wave = 2, param = "phase", form = "dial", step = 30, label = "Clarifier", x = 520, y = 490, w = 90, h = 90 },
        },
        media = {
            kind = "media", id = "speaker", film = "pictures/receiver_speaker.png", x = 880, y = 100, w = 340, h = 300,
            length_ms = 0, autoplay = true, controls = {}, scrub = false, show_time = false, screen_does = "none",
            bands = {
                { id = "voice", label = "Kalvoy", sound = "sounds/radio_voice.wav", color = "gold",
                  tune = { from = "ctl:1", at = NB.KALVOY_CHANNEL, width = 2 }, x = 960, y = 420, w = 40, h = 100 },
                { id = "static", label = "Static", sound = "sounds/radio_static.wav", volume = 60, color = "slate",
                  x = 1100, y = 420, w = 40, h = 100 },
            },
        },
        layout = { try = { x = 330, w = 160 } },
        hints = {
            "The card on the set lists the coast stations. Kalvoy's the one behind us tonight.",
            "Turn Tuning until the green wave fits the faint one; the voice comes up as Kalvoy comes in. Then turn the Clarifier.",
            "Tuning 4, Clarifier 150, then write it down.",
        },
        on_solve = function()
            NB.lines({
                { "narrator", "Through the static, a woman's voice, slow and clear: \"" .. NB.KALVOY[1] .. "\"" },
                { "narrator", "\"" .. NB.KALVOY[2] .. "\"" },
                "I take it down in pencil on a telegram form. A case code, reset to the rescue year. Something of his is locked with a year.",
            })
            NB.know("k_case_hint", "Kalvoy Radio, night 3, for Mr. Vestby: \"Search continues? Plate intact? Advise. Case code reset to the rescue year.\"")
        end,
    })
end

-- ── P4b: the attache case ───────────────────────────────────────────────────
function NB.case()
    if neo.flag.f_case_opened then return NB.doc("telegram") end
    neo.puzzle.code({
        id = "case", title = "The attache case", prompt = "Four brass wheels.", answer = "1901", color = { 70, 52, 40 },
        try_label = "Open",
        wrong_text = "The catches don't move.",
        hints = {
            "The radio message for Vestby said what the code is.",
            "What year were the Fulmar men rescued? It's on the poster in the lounge.",
            "1-9-0-1.",
        },
        on_solve = function()
            neo.flag.f_case_opened = true
            neo.tasks.done("night3")
            NB.lines({
                "\"The presentation plate is not to be removed under any circumstances.\" Why would anyone care about a plate?",
                "(His notes.) \"Lidal: no. Line's own man.\" Hm.",
            })
            NB.know("k_plate_secret", "Mr. Vestby's case: a telegram from R. Rask: \"Recover quietly. The presentation plate is not to be removed under any circumstances.\"")
            NB.doc("telegram")
        end,
    })
end

-- ── P6: sorting the Kvalhamn mail ───────────────────────────────────────────
NB.PARCELS = {
    { "KVH-2", "Harbor Fish Hall" }, { "KVH-1", "Mrs. Nygaard, Kirkegata" }, { "KVH-R", "Bakken Farm" },
    { "KVH-PR", "J. Solli, to be called for" }, { "KH-07", "N. Aune, to be called for" }, { "KVH-1", "Kvalhamn Library" },
    { "KVH-2", "Net Mender, Quay 3" }, { "KVH-R", "Lia Farm, past the bridge" }, { "KVH-1", "Dr. Fenstad, Polar Museum" },
    { "KVH-PR", "T. Eide, to be called for" },
}
NB.BINS = { "KVH-1", "KVH-2", "KVH-R", "KVH-PR", "QUERY" }
local TOVE_SAYS = {
    ["KVH-1"] = "KVH-1 is the town, love. Its own sack.",
    ["KVH-2"] = "That's a harbor code, love.",
    ["KVH-R"] = "Rural boxes. Farms past the bridge.",
    ["KVH-PR"] = "PR is to be called for. That sack there.",
    ["KH-07"] = "That code isn't on my chart. Anything odd goes on the query shelf.",
}

function NB.sorting()
    if neo.flag["solved.sorting"] then return say("All sorted. Just the one on the query shelf.") end
    neo.puzzle.custom({
        id = "sorting", title = "The Kvalhamn mail", color = { 70, 96, 80 },
        prompt = "Click a parcel, then its sack, or the query shelf.",
        hints = {
            "Every code on the chart has a sack. Anything else waits on the query shelf.",
            "One parcel has a code that isn't on Tove's chart. You've seen codes like it at Brannfjord.",
            "KH-07 is the old code for Kvalhamn poste restante. Put it on the shelf, then look at it.",
        },
        enter = function(p) p.state.done = {} end,
        -- (Its answer for the editor's Check solvable: each parcel left to its sack, the odd code to the query shelf.)
        solve = function(p)
            local out = {}
            for i, parcel in ipairs(NB.PARCELS) do
                if not p.state.done[i] then
                    out[#out + 1] = "click puzzle:parcel:" .. i
                    out[#out + 1] = "click puzzle:bin:" .. (parcel[1] == "KH-07" and "QUERY" or parcel[1])
                end
            end
            return out
        end,
        draw = function(p, d)
            local st = p.state
            d.fill(30, 100, 600, 120, PAPER)
            d.text("KVH-1 town   KVH-2 harbor district   KVH-R rural boxes   KVH-PR to be called for", 46, 110, 570, 100, 20, INK, -1, false)
            d.text("Tove's chart", 660, 110, 300, 28, 20, PAPER, -1, true)
            local left = 0
            for i, parcel in ipairs(NB.PARCELS) do
                if not st.done[i] then
                    left = left + 1
                    local c, r = (i - 1) % 5, math.floor((i - 1) / 5)
                    local x, y = 30 + c * 244, 250 + r * 124
                    local picked = st.sel == i
                    d.fill(x, y, 232, 108, picked and { 200, 170, 110 } or { 180, 140, 96 })
                    d.frame(x, y, 232, 108, picked and "yellow" or { 110, 80, 50 }, picked and 4 or 1)
                    d.text(parcel[1], x, y + 8, 232, 30, 22, INK, 0, true)
                    d.text(parcel[2], x + 8, y + 46, 216, 56, 16, INK, 0, false)
                    d.spot("parcel:" .. i, x, y, 232, 108, function() st.sel = i end)
                end
            end
            for b, bin in ipairs(NB.BINS) do
                local x = 30 + (b - 1) * 204
                d.fill(x, 540, 192, 90, bin == "QUERY" and { 120, 110, 90 } or { 210, 200, 170 })
                d.frame(x, 540, 192, 90, INK, 1)
                d.text(bin == "QUERY" and "Query shelf" or bin, x, 570, 192, 30, 20, INK, 0, true)
                d.spot("bin:" .. bin, x, 540, 192, 90, function()
                    local i = st.sel
                    if not i then return end
                    st.sel = nil
                    local code = NB.PARCELS[i][1]
                    local want = code == "KH-07" and "QUERY" or code
                    if bin == want then
                        st.done[i] = true
                    else
                        neo.say("tove", TOVE_SAYS[code])
                    end
                end)
            end
            if left == 0 then
                p.solve()
                neo.say("tove", "Nine in their sacks. And one for the query shelf. Have a look at it, would you?")
                neo.go("c_query")
            end
        end,
    })
end

-- ── P7: the chart ───────────────────────────────────────────────────────────
-- Skarsund's beach and the landmarks, in the chart picture's points; a bearing (clockwise from north) runs in the
-- direction (sin, -cos).
NB.CHART = {
    camp = { 658, 450 },
    marks = {
        { id = "spire", label = "Spire", x = 860.7, y = 333 },
        { id = "skerry", label = "Seal Skerry", x = 506.3, y = 322.7 },
        { id = "light", label = "Light", x = 721, y = 212.4 },
        { id = "summit", label = "Summit 412", x = 769.6, y = 424.8 },
    },
    -- (The shore, as { y, x } down the chart: water lies west of it.)
    shore = { { 0, 820 }, { 108, 784 }, { 216, 712 }, { 315, 685 }, { 378, 694 }, { 450, 658 }, { 522, 685 }, { 585, 649 }, { 720, 676 } },
}
local function shore_x(y)
    local s = NB.CHART.shore
    for i = 1, #s - 1 do
        local a, b = s[i], s[i + 1]
        if y >= a[1] and y <= b[1] then return a[2] + (b[2] - a[2]) * (y - a[1]) / (b[1] - a[1]) end
    end
    return 676
end
local function dir(bearing)
    local r = math.rad(bearing)
    return math.sin(r), -math.cos(r)
end
local function mark(id)
    for _, m in ipairs(NB.CHART.marks) do if m.id == id then return m end end
end
local function crossing(l1, l2)
    local a, b = mark(l1.mark), mark(l2.mark)
    if a == b then return nil end
    local dx1, dy1 = dir(l1.bearing)
    local dx2, dy2 = dir(l2.bearing)
    local den = dx1 * dy2 - dy1 * dx2
    if math.abs(den) < 1e-6 then return nil end
    local ex, ey = b.x - a.x, b.y - a.y
    local t = (ex * dy2 - ey * dx2) / den
    local u = (ex * dy1 - ey * dx1) / den
    if t <= 0 or u <= 0 then return nil end
    local x, y = a.x + t * dx1, a.y + t * dy1
    if x < 0 or x > 1280 or y < 0 or y > 720 then return nil end
    return x, y
end

function NB.chart()
    neo.puzzle.custom({
        id = "chart", picture = "pictures/c_chart.png",
        levels = { deckhand = { show_crossing = true } },
        hints = {
            "The engraving gives two bearings from the camp. The chart's margin says how to draw them.",
            "The men looked from the camp to the spire at 60, so from the spire the camp lies at 240. Do the same for the skerry.",
            "Spire at 240, Seal Skerry at 130. They cross at Skarsund.",
        },
        enter = function(p)
            p.state.sel, p.state.lines = "spire", {}
            p.state.bearing = { spire = 0, skerry = 0, light = 0, summit = 0 }
        end,
        -- (Its answer for the editor's Check solvable: the back bearings from the spire and Seal Skerry drawn, then
        -- the camp marked where they cross.)
        solve = function(p)
            local out, st = {}, p.state
            if #st.lines > 0 then out[#out + 1] = "click puzzle:clear" end
            for _, line in ipairs({ { "spire", 240 }, { "skerry", 130 } }) do
                out[#out + 1] = "click puzzle:mark:" .. line[1]
                local turn = (line[2] - st.bearing[line[1]]) % 360
                for _ = 1, math.floor(turn / 30) do out[#out + 1] = "click puzzle:turn:30" end
                for _ = 1, math.floor((turn % 30) / 10) do out[#out + 1] = "click puzzle:turn:10" end
                out[#out + 1] = "click puzzle:draw"
            end
            out[#out + 1] = "click puzzle:camp"
            return out
        end,
        draw = function(p, d) NB.draw_chart(p, d) end,
    })
end

function NB.draw_chart(p, d)
    local st = p.state
    for _, l in ipairs(st.lines) do
        local m = mark(l.mark)
        local dx, dy = dir(l.bearing)
        d.line(m.x, m.y, m.x + dx * 1400, m.y + dy * 1400, { 190, 40, 40 }, 3)
    end
    for i = 1, #st.lines do
        for j = i + 1, #st.lines do
            local x, y = crossing(st.lines[i], st.lines[j])
            if x then d.circle(x, y, 11, { 190, 40, 40 }, false) end
        end
    end
    local m = mark(st.sel)
    local dx, dy = dir(st.bearing[st.sel])
    d.line(m.x, m.y, m.x + dx * 1400, m.y + dy * 1400, { 255, 255, 255, 150 }, 6)
    d.line(m.x, m.y, m.x + dx * 1400, m.y + dy * 1400, { 40, 40, 60, 200 }, 2)
    d.circle(m.x, m.y, 13, "yellow", false)
    if p.def.show_crossing then
        local turning = { mark = st.sel, bearing = st.bearing[st.sel] }
        for _, l in ipairs(st.lines) do
            local x, y = crossing(turning, l)
            if x then d.circle(x, y, 9, "yellow", true) end
        end
    end
    -- (The controls.)
    d.fill(16, 556, 1036, 158, { 30, 34, 48, 220 })
    for i, mk in ipairs(NB.CHART.marks) do
        d.button("mark:" .. mk.id, 32 + (i - 1) * 176, 646, 164, 52, mk.label, function() st.sel = mk.id end)
    end
    local function turn(by) st.bearing[st.sel] = (st.bearing[st.sel] + by) % 360 end
    d.button("turn:-30", 32, 572, 80, 52, "-30", function() turn(-30) end)
    d.button("turn:-10", 120, 572, 80, 52, "-10", function() turn(-10) end)
    d.text(mark(st.sel).label .. ": " .. st.bearing[st.sel], 208, 584, 300, 30, 22, "yellow", 0, true)
    d.button("turn:10", 516, 572, 80, 52, "+10", function() turn(10) end)
    d.button("turn:30", 604, 572, 80, 52, "+30", function() turn(30) end)
    d.button("draw", 720, 572, 150, 52, "Draw", function()
        st.lines[#st.lines + 1] = { mark = st.sel, bearing = st.bearing[st.sel] }
    end)
    d.button("clear", 886, 572, 150, 52, "Clear", function() st.lines = {} end)
    d.button("camp", 760, 646, 276, 52, "Mark the camp", function() NB.mark_camp(p) end)
end

function NB.mark_camp(p)
    local st = p.state
    local cx, cy = NB.CHART.camp[1], NB.CHART.camp[2]
    local first
    for i = 1, #st.lines do
        for j = i + 1, #st.lines do
            local x, y = crossing(st.lines[i], st.lines[j])
            if x then
                if (x - cx) ^ 2 + (y - cy) ^ 2 <= 25 * 25 then
                    p.solve()
                    neo.flag.f_chart_solved = true
                    neo.tasks.done("chart")
                    NB.lines({ { "lidal", "Skarsund. Sisters' Cove. Three kilometers from the quay." },
                        { "lidal", "If they left anything, it's there. Old crews built cairns. With tins in them. For records." } })
                    NB.know("k_cove", "The chart: back bearings from the spire (240) and Seal Skerry (130) cross at Skarsund, under two peaks. Sisters' Cove.")
                    NB.progress()
                    return
                end
                first = first or { x, y }
            end
        end
    end
    if not first then
        if #st.lines < 2 then return neo.say("lidal", "Two lines, my dear. Where they cross, that's your camp.") end
        for _, l in ipairs(st.lines) do
            if (l.mark == "spire" and l.bearing == 60) or (l.mark == "skerry" and l.bearing == 310) then
                return neo.say("lidal", "They don't meet. You drew where the men looked. Draw back toward the men.")
            end
        end
        return neo.say("lidal", "They don't meet anywhere on the chart.")
    end
    if first[1] < shore_x(first[2]) - 11 then
        return neo.say("lidal", "In the middle of the fjord. They'd have drowned.")
    end
    neo.say("lidal", "Wrong shape. Two peaks, the taller on the left.")
end
