-- Part of the Krolmeister Project (2019-2026).
-- The Northbound Mail: Margo's casebook (her photos, compared two at a time; the timeline; documents read) and the
-- puzzles opened from it: the timeline by the bells (P1), the knot (P2) and the painting's hoist (P5). Each screen is
-- a NEO custom puzzle drawn with neo.draw.

local function say(t) neo.say("player", t) end
local INK, PAPER, DIM = { 40, 34, 28 }, { 236, 228, 206 }, { 120, 110, 96 }

-- ── documents ───────────────────────────────────────────────────────────────
NB.DOCS = {
    bellcard = { "The Ship's Bells", {
        "A bell is struck every half hour. A watch is four hours.",
        "Watches begin at 00:00, 04:00, 08:00, 12:00, 16:00 and 20:00.",
        "Half an hour into a watch: one bell. The next hour: two bells. And so on, to eight bells at the watch's end.",
        "So: 19:00 is six bells. 20:00 is eight bells. 20:30 one bell, 21:00 two bells, 21:30 three, 22:00 four, and midnight eight bells.",
    } },
    regbook = { "Registered Mail Book", {
        "Mon 17 Aug, 07:45. One parcel, Kvalhamn Polar Museum. Received from courier M. Holt. Seals sound. T.H.",
        "20:00. Inspected at courier's request. Seals sound. M.H. / T.H.",
        "24:00. Parcel opened at courier's request. Contents: one brick, in newspaper. M.H. / T.H.",
    } },
    watchlog = { "Watch Log, Mail Deck", {
        "Mon 17 Aug. 22:00 (four bells): watch taken at the foot of the mail deck stairs. A. Strand.",
        "Rounds at each bell, cabin deck fore and aft.",
        "Down the stairs: none until 24:00. 24:00: T.H., M.H. (purser and courier).",
    } },
    routechart = { "Route Codes, Kvalhamn", {
        "KVH-1   Kvalhamn town",
        "KVH-2   Kvalhamn harbor district",
        "KVH-R   Rural boxes (farms past the bridge)",
        "KVH-PR  To be called for (poste restante)",
        "Anything else: the query shelf.",
    } },
    official = { "The Rescue of the Fulmar Men, by Capt. T. Rask (1903)", {
        "\"...for three days we searched the fogbound skerries, and on the 21st of August, 1901, by Providence and " ..
        "seamanship, I sighted them: eleven starving men on a headland under twin peaks...\"",
        "(The book says nothing of how he knew where to look.)",
    } },
    log1901 = { "Lysnes Telegraph Station Log, August 1901", {
        "18 Aug. Sent: ELEVEN FULMAR MEN ALIVE AT SISTERS COVE UNDER TWIN PEAKS SEND SHIP. N. AUNE.",
        "  (Operator's note: sender frostbitten, came over the mountain on foot.)",
        "19 Aug. Received from SS Gerda: COMING. RASK.",
    } },
    telegram = { "In Mr. Vestby's case", {
        "Telegram: RECOVER QUIETLY. THE PRESENTATION PLATE IS NOT TO BE REMOVED UNDER ANY CIRCUMSTANCES. R. RASK.",
        "His notes: \"Suspects: Holt (careless), Dahle (fanatic), Moen (boy). Lidal: no. Line's own man.\"",
        "A letter of authority from the Rask Coastal Line: the bearer may take custody of the compass.",
    } },
    record = { "The Cairn Record", {
        "\"Sisters Cove, 21 August 1901. Nils Aune left this camp on 14 August to cross the mountain for help.",
        "Today Capt. Rask of the Gerda came, fetched by him. If none of us lives to say it, let this say it:",
        "N. Aune brought us home. A. Morkedal, leader.\"",
        "Eleven signatures.",
    } },
    verse = { "Runa's cut verse (collected at Lysnes)", {
        "Who walked the mountain, who walked alone,",
        "with a needle that sticks and the stars for his own?",
        "Not the man of the Gerda, warm in his bed:",
        "the quiet man walked, so the old women said.",
    } },
    flagcard = { "Coast Pilot Code (Eskil's card)", {} },
}
-- (A document is in the casebook once read, or once what it says is known.)
NB.DOC_KNOWN = { bellcard = "k_bells", watchlog = "k_watchlog", routechart = "k_routecodes", log1901 = "k_telegram1901",
    telegram = "k_plate_secret", record = "f_tin_open", verse = "f_runa_verse", official = "k_rescue_year" }
NB.DOC_ORDER = { "bellcard", "official", "regbook", "watchlog", "routechart", "flagcard", "verse", "telegram", "log1901", "record" }

-- The flags of the old coast pilot code: id, word, picture.
NB.FLAGS = {
    { "good", "GOOD" }, { "voyage", "VOYAGE" }, { "thanks", "THANK YOU" }, { "mail", "MAIL" },
    { "no", "NO" }, { "yes", "YES" }, { "help", "HELP" }, { "coming", "COMING" },
    { "land", "LAND" }, { "ship", "SHIP" }, { "wait", "WAIT" }, { "allwell", "ALL WELL" },
}
function NB.flag_picture(id) return "flags/" .. id .. ".png" end

local function draw_flag(d, id, x, y, w, h)
    if not d.picture(NB.flag_picture(id), x, y, w, h) then
        d.fill(x, y, w, h, "gray")
        d.text(id, x, y + 4, w, h, 12, "white", 0, true)
    end
    d.frame(x, y, w, h, INK, 1)
end
NB.draw_flag = draw_flag

function NB.doc(id)
    neo.flag["doc_" .. id] = true
    local doc = NB.DOCS[id]
    neo.puzzle.custom({
        id = "doc_" .. id, title = doc[1], color = { 60, 52, 44 },
        draw = function(p, d)
            d.fill(60, 70, 1160, 590, PAPER)
            d.frame(60, 70, 1160, 590, { 150, 130, 100 }, 3)
            if id == "flagcard" then
                for i, f in ipairs(NB.FLAGS) do
                    local c, r = (i - 1) % 4, math.floor((i - 1) / 4)
                    local x, y = 120 + c * 260, 100 + r * 150
                    draw_flag(d, f[1], x, y, 120, 80)
                    d.text(f[2], x - 30, y + 88, 180, 26, 18, INK, 0, true)
                end
                draw_flag(d, "query", 120 + 3 * 260 + 160, 100, 60, 80)
                d.text("Return a greeting with THANK YOU, then the greeting. Answer a question with YES or NO, then its subject. " ..
                    "A red pennant asks a question.", 100, 560, 1080, 80, 18, INK, -1, false)
                return
            end
            local y = 100
            for _, line in ipairs(doc[2]) do
                y = y + d.text(line, 100, y, 1080, 200, 22, INK, -1, false) + 16
            end
        end,
    })
end

-- ── the casebook ────────────────────────────────────────────────────────────
local function photos_taken()
    local list = {}
    for _, id in ipairs(NB.PHOTO_ORDER) do if neo.flag[id] then list[#list + 1] = id end end
    return list
end
local function cards_known()
    local n = 0
    for i = 1, 8 do if neo.flag["card" .. i] then n = n + 1 end end
    return n
end

function NB.casebook()
    neo.puzzle.custom({
        id = "casebook", title = "Casebook", color = { 44, 40, 36 },
        prompt = "Choose two photos to compare them side by side.",
        enter = function(p) p.state.sel = {} end,
        draw = function(p, d)
            local list = photos_taken()
            local sel = p.state.sel
            for i, id in ipairs(list) do
                local c, r = (i - 1) % 5, math.floor((i - 1) / 5)
                local x, y = 50 + c * 240, 100 + r * 170
                local picked = sel[1] == id or sel[2] == id
                if not d.picture(NB.PHOTOS[id][1], x, y, 200, 125) then d.fill(x, y, 200, 125, "gray") end
                d.frame(x - 3, y - 3, 206, 131, picked and "yellow" or { 120, 110, 90 }, picked and 4 or 1)
                d.text(NB.PHOTO_NAMES[id], x - 10, y + 130, 220, 24, 16, picked and "yellow" or PAPER, 0, false)
                d.spot("photo:" .. id, x, y, 200, 125, function()
                    if sel[1] == id then table.remove(sel, 1) return end
                    if sel[2] == id then table.remove(sel, 2) return end
                    sel[#sel + 1] = id
                    if #sel > 2 then table.remove(sel, 1) end
                end)
            end
            if #sel == 2 then
                d.button("compare", 50, 640, 180, 44, "Compare", function() NB.compare(sel[1], sel[2]) end)
            end
            if cards_known() > 0 and not neo.flag.f_timeline_solved then
                d.button("timeline", 250, 640, 220, 44, "By the bells", function() NB.timeline() end)
            end
            d.button("docs", 490, 640, 200, 44, "Documents", function() NB.documents() end)
        end,
    })
end

function NB.documents()
    neo.puzzle.custom({
        id = "documents", title = "Documents", color = { 44, 40, 36 },
        draw = function(p, d)
            local y = 80
            for _, id in ipairs(NB.DOC_ORDER) do
                local known = neo.flag["doc_" .. id] or neo.flag[NB.DOC_KNOWN[id] or ""] or (id == "flagcard" and neo.has("item_flagcard"))
                if known then
                    d.button("doc:" .. id, 120, y, 760, 44, NB.DOCS[id][1], function() NB.doc(id) end)
                    y = y + 54
                end
            end
            if y == 80 then d.text("Nothing read yet.", 120, 100, 800, 40, 22, PAPER, -1, false) end
            d.button("back", 40, 664, 180, 44, "Casebook", function() NB.casebook() end)
        end,
    })
end

function NB.compare(a, b)
    local pair = {}
    pair[a], pair[b] = true, true
    if pair.ph_brick and pair.ph_knotboard then
        if neo.flag.f_knot_matched then return say("The Packet Hitch. Already matched.") end
        return NB.knot()
    end
    if pair.ph_handover and pair.ph_knotboard then
        NB.know("k_knot_original", "The handover parcel was tied with the Post Office Knot (number seven on the board).")
        return say("The handover parcel's knot: number seven on the board, the Post Office Knot. Neat, official.")
    end
    if pair.ph_poster and pair.ph_painting then
        if neo.flag.f_painting_decoded then return say("HELP, COMING, LAND. Help is coming overland.") end
        return NB.painting()
    end
    if pair.ph_handover and pair.ph_brick then
        return say("Crisp wax and a post office knot this morning; soft wax and a fancy knot at midnight. Not the same parcel.")
    end
    say("Nothing new side by side.")
end

-- ── P1: the evening by the bells ────────────────────────────────────────────
NB.CARDS = {
    { "Dinner begins: six bells. (Tove)", 1 },
    { "Maren and Tove check the cage, seals hard: eight bells, before the main course. (Maren)", 3 },
    { "Captain Lidal leaves \"for his pills\": one bell. (Edmund)", 4 },
    { "Runa begins her set: one bell. (Runa)", 4 },
    { "The Lunds leave for \"a walk\": two bells. (the Lunds)", 5 },
    { "Captain Lidal returns: three bells. (Edmund)", 6 },
    { "Mr. Strand takes his stool; nobody goes down after: four bells. (the watch log)", 7 },
    { "Brick found: eight bells, midnight. (Night 1)", 11 },
}
NB.SLOTS = { "19:00", "19:30", "20:00", "20:30", "21:00", "21:30", "22:00", "22:30", "23:00", "23:30", "24:00" }

function NB.timeline()
    neo.puzzle.custom({
        id = "timeline", title = "The evening by the bells", color = { 34, 40, 56 },
        prompt = "Click a card, then the time it belongs to. Check when every card is placed.",
        hints = {
            "Every card speaks in bells. The card in your cabin turns bells into clock time.",
            "Watches start at 16:00 and 20:00 here: six bells after 16:00 is 19:00; one bell after 20:00 is 20:30.",
            "Six bells 19:00, eight bells 20:00, one 20:30, two 21:00, three 21:30, four 22:00, and the last eight bells is midnight.",
        },
        enter = function(p)
            neo.var.placed = neo.var.placed or {}
        end,
        -- (Its answer for the editor's Check solvable: each card known put at its time, then Check.)
        solve = function(p)
            local out, placed = {}, neo.var.placed or {}
            for i, c in ipairs(NB.CARDS) do
                if neo.flag["card" .. i] and placed[i] ~= c[2] then
                    out[#out + 1] = "click puzzle:card:" .. i
                    out[#out + 1] = "click puzzle:slot:" .. c[2]
                end
            end
            out[#out + 1] = "click puzzle:check"
            return out
        end,
        draw = function(p, d)
            local placed = neo.var.placed
            local y = 96
            for i, c in ipairs(NB.CARDS) do
                if neo.flag["card" .. i] then
                    local picked = p.state.sel == i
                    d.fill(30, y, 660, 60, picked and { 110, 100, 50 } or { 236, 228, 206 })
                    d.frame(30, y, 660, 60, picked and "yellow" or { 140, 130, 110 }, picked and 4 or 1)
                    d.text(i .. ". " .. c[1], 42, y + 4, 530, 54, 16, picked and "white" or INK, -1, false)
                    if placed[i] then d.text(NB.SLOTS[placed[i]], 576, y + 16, 104, 28, 20, picked and "white" or "blue", 1, true) end
                    d.spot("card:" .. i, 30, y, 660, 60, function() p.state.sel = i end)
                    y = y + 66
                end
            end
            for s, t in ipairs(NB.SLOTS) do
                local sy = 96 + (s - 1) * 50
                d.fill(730, sy, 300, 44, { 52, 60, 84 })
                d.frame(730, sy, 300, 44, { 120, 130, 160 }, 1)
                local here = {}
                for i = 1, 8 do if placed[i] == s and neo.flag["card" .. i] then here[#here + 1] = tostring(i) end end
                d.text(t .. (#here > 0 and ("   card " .. table.concat(here, ", ")) or ""), 744, sy + 8, 280, 30, 18, "white", -1, false)
                d.spot("slot:" .. s, 730, sy, 300, 44, function()
                    if p.state.sel then
                        placed[p.state.sel] = s
                        p.state.sel = nil
                    end
                end)
            end
            d.button("check", 1060, 560, 180, 48, "Check", function() NB.check_timeline(p) end)
        end,
    })
end

function NB.check_timeline(p)
    local placed = neo.var.placed
    local wrong = nil
    for i, c in ipairs(NB.CARDS) do
        if neo.flag["card" .. i] and placed[i] and placed[i] ~= c[2] then
            placed[i] = nil
            wrong = wrong or i
        end
    end
    if wrong then
        if wrong == 8 then return p.wrong("That's the first eight bells. The brick was found at the last one, at midnight.") end
        return p.wrong("Card " .. wrong .. " pops back. Read its bells against the bell card.")
    end
    for i = 1, 8 do
        if not neo.flag["card" .. i] then return say("Some of the evening's still missing. Who else was at dinner, and who kept the watch?") end
        if not placed[i] then return say("Every card needs a time.") end
    end
    p.solve()
    neo.flag.f_timeline_solved = true
    neo.tasks.done("timeline")
    NB.lines({
        "Eight bells, seals hard. Four bells, Mr. Strand sits down. Between them: 20:10 to 22:00.",
        "Out of the saloon in that window: Captain Lidal. The Lunds. Eskil.",
    })
    NB.know("k_window", "The window: 20:10 to 22:00. Away from the table in it: Captain Lidal (one bell to three bells), the Lunds (from two bells), Eskil (on duty).")
    NB.progress()
end

-- ── P2: the knot ────────────────────────────────────────────────────────────
NB.KNOTS = { "Reef Knot", "Bowline", "Clove Hitch", "Sheet Bend", "Round Turn", "Figure Eight", "Post Office Knot",
    "Fisherman's Knot", "Timber Hitch", "Sheepshank", "Rolling Hitch", "Packet Hitch" }
function NB.knot()
    neo.puzzle.custom({
        id = "knot", picture = "pictures/c_knotboard.png",
        hints = {
            "You photographed a whole board of knots in Silvik. The brick's knot is in the corner.",
            "Look for the extra crossing turn on the brick's knot, and where its tail goes.",
            "The one with the extra crossing turn like a little ladder, tail tucked under: the Packet Hitch.",
        },
        draw = function(p, d)
            d.fill(16, 626, 560, 88, { 30, 26, 22, 220 })
            if not d.picture("pictures/knot_inset.png", 24, 632, 120, 76) then d.fill(24, 632, 120, 76, "sand") end
            d.text("The brick's knot. Which one on the board?", 160, 640, 400, 60, 20, "white", -1, false)
            for i = 1, 12 do
                local c, r = (i - 1) % 4, math.floor((i - 1) / 4)
                local x, y = 80 + c * 280, 101 + r * 173
                d.spot("knot:" .. i, x, y, 280, 173, function()
                    if i == 12 then
                        p.solve()
                        say("That's it. \"Packet Hitch. Tied on mail sacks by the old packet-boat crews. Seldom seen today.\"")
                        NB.learn_knot()
                    elseif i == 7 then
                        p.wrong("That's the post office knot. The handover parcel had that one. Not the brick.")
                    else
                        p.wrong("Close, but the tail runs the other way.")
                    end
                end, "look")
            end
        end,
    })
end

-- ── P5: the painting's hoist ────────────────────────────────────────────────
function NB.painting()
    neo.puzzle.custom({
        id = "painting", title = "Poster and painting", color = { 34, 40, 56 },
        prompt = "Side by side. What does the poster leave out?",
        hints = {
            "The poster and the painting aren't the same size. Compare them.",
            "What's on the headland at the left of the painting? Read it with Eskil's card.",
            "Red-yellow halves HELP, blue triangle COMING, green with yellow border LAND.",
        },
        enter = function(p) p.state.words = {} p.state.row = 1 end,
        -- (Its answer for the editor's Check solvable: the headland found, then the hoist read top to bottom.)
        solve = function(p)
            local out = {}
            if not p.state.found then out[#out + 1] = "click puzzle:headland" end
            out[#out + 1] = "click puzzle:row:1"
            for _, id in ipairs({ "help", "coming", "land" }) do out[#out + 1] = "click puzzle:word:" .. id end
            out[#out + 1] = "click puzzle:read"
            return out
        end,
        draw = function(p, d)
            if not p.state.found then
                d.picture("pictures/c_poster.png", 30, 140, 600, 338)
                d.picture("pictures/c_painting.png", 650, 140, 600, 338)
                d.text("Poster (lounge)", 30, 490, 600, 28, 18, "white", 0, false)
                d.text("Painting (Kalvoy light)", 650, 490, 600, 28, 18, "white", 0, false)
                d.spot("poster", 30, 140, 600, 338, function() say("The poster. Same steamer, same men. Where does it end?") end, "look")
                d.spot("painting", 800, 140, 450, 338, function() say("Same steamer, same men. The difference is somewhere else.") end, "look")
                d.spot("headland", 650, 140, 150, 338, function()
                    p.state.found = true
                    say("The headland! The poster cuts it off. A flagpole, and three flags, one above another.")
                end, "look")
                return
            end
            d.text("The hoist on the headland, top to bottom. Click a flag, then its word.", 40, 100, 1200, 30, 20, "white", -1, false)
            local ids = { "help", "coming", "land" }
            for r, id in ipairs(ids) do
                local y = 170 + (r - 1) * 130
                local on = p.state.row == r
                d.frame(30, y - 10, 470, 110, on and "yellow" or { 90, 100, 130 }, on and 4 or 1)
                draw_flag(d, id, 50, y, 135, 90)
                d.text(p.state.words[r] or "?", 210, y + 28, 270, 36, 28, on and "yellow" or "white", -1, true)
                d.spot("row:" .. r, 30, y - 10, 470, 110, function() p.state.row = r end)
            end
            for i, f in ipairs(NB.FLAGS) do
                local c, r = (i - 1) % 3, math.floor((i - 1) / 3)
                d.button("word:" .. f[1], 560 + c * 230, 160 + r * 70, 216, 52, f[2], function()
                    p.state.words[p.state.row] = f[2]
                    p.state.row = p.state.row % 3 + 1
                end)
            end
            d.button("read", 560, 470, 220, 52, "Read it", function()
                local w = p.state.words
                if not neo.has("item_flagcard") then return say("I can't read these without Eskil's card.") end
                if w[1] == "HELP" and w[2] == "COMING" and w[3] == "LAND" then
                    p.solve()
                    neo.flag.f_painting_decoded = true
                    NB.lines({ "HELP. COMING. LAND. \"Help is coming overland.\"",
                        "They weren't waiting to be found. They knew someone was coming." })
                    NB.know("k_hoist", "The painting's hoist, read with Eskil's card: HELP, COMING, LAND. \"Help is coming overland.\" The poster crops it out.")
                else
                    p.wrong("That doesn't read as anything.")
                end
            end)
        end,
    })
end
