-- Part of the Krolmeister Project (2019-2026). MIT license.
-- The Sealed Floor: the documents Margo reads, each on a sheet of paper in the engine's reader, and kept with the
-- documents to read again. Reading one sets its flag (doc_will, doc_marks...). The register's margin notes teach
-- facts for the case board (the notebook), where two deductions can be made.

E.docs = {
    doc_will = { title = "Last wishes of Maren Halder, 1975 (copy)",
        text = "The third floor of the old building shall stay sealed until the hotel turns one hundred. On that day my door opens to whoever can read the way up the Grat as I marked it. My rooms and all I kept go to the line of the child I could not keep, whom my papers name." },
    doc_marks = { title = "Her notebook: \"My marks\"",
        text = "My marks, so the maids can find me and the guests can find the hut.\n\nOne bar: straight on. A hook: turn the way it hooks. Two bars: steep, use your hands. A dot: rest, or a hut. A ring: water. A cross: danger, do not go.\n\nWait at a dot until the weather lets you on.",
        marks = true },
    doc_up_grat = { title = "Her notebook: \"Up the Grat\"",
        text = "Up the Grat, as I take it.\n\nStraight up from the church.\nWater at Sennalp.\nRight at the split boulder.\nHands on the Steps.\nRest at the hut.\nStraight along the ridge to the top." },
    doc_trailmap = { title = "Photo: the trail map in the bar",
        text = "Six marks, by place: church: a bar. Sennalp: a hook to the left. Split boulder: a hook to the right. The Steps: two bars. Hut: a dot. Ridge: a bar.\n\nSigned \"J.H. 1925\": Josef Halder, her father." },
    doc_clipping = { title = "Newspaper clipping, January 1926",
        text = "BELLBOY DISMISSED IN MOUNTAIN HOTEL THEFT.\n\nNecklace vanishes from bolted suite. Youth held night passkey. Owner \"deeply ashamed.\"" },
    doc_affair = { title = "The Edelgrat Affair, A. Vogt, 1998",
        text = "Summary: Felix Brandt saw the necklace at 22:40, held the only passkey, and could not account for himself. Chapter four proposes he used the laundry chute." },
    doc_founder_letter = { title = "To whoever opens my door",
        text = "I kept what I found, and I kept quiet. Not from shame. From want of anyone who would believe me.\n\nEverything is here. Read it in order. Begin with the register; end with the seat.\n\nIf my words burn, look at what I saw.\n\nM.H., 1975" },
    doc_register = { title = "The register, 9-10 January 1926: her margin notes",
        text = "Gala supper.\n22:40 bell 21 (service). F. up with milk and brandy.\n23:00 Hr W. to the smoking room. Chit signed.\n23:10 bell 21, the other flag. No order. Tube to 21: Fr W. says a mistake, her sleeve caught a cord.\n23:15 Mrs A. (22) rings: rats in the wall.\n23:20 F. whistles the smoking room: telegram for Hr W. Anton says he stepped out.\n23:32 Hr W. back. Took the telegram himself.\n00:40 alarm from 21.\n06:00 dumbwaiter at the top. It sleeps at the kitchen.\n\nF. was with me at the desk from 22:50 until the alarm, save 23:20 when he went to the tube. Father says this is not to be written. I write it.\n\nGuests: 21: Hr and Fr A. Wexham. 22: Mrs Albright. 23: Miss V. Wexham (6) and nurse." },
    doc_letters = { title = "Felix Brandt's letters to Maren" },
    doc_photos = { title = "Photographs, M.H.",
        text = "The hotel opening, 14 Dec 1925.\nThe linen room, 10 Jan 1926, 06:10: the window seat; its board sits high.\nA chamois bag beside the newspaper of 9 February 1926.\nIda, aged 1 to 12, outside ROTH, CLOCKS.",
        picture = "photos/linen_1926.png" },
    doc_adoption = { title = "A note, September 1926",
        text = "September 1926. The child, a girl, Ida, given into the care of the family of Matthias Roth, clockmaker, Kesselbrunn. Arranged by J. Halder. The mother is not to be named.\n\nUnderneath, in Maren's hand: \"Her mother is Maren Halder. Her father is Felix Brandt. Let this be read.\"" },
    doc_tube_plan = { title = "Floor plan, by the bedroom door",
        text = "Sitting room tubes, door to window: Lodge, Kitchen, 21.\n\nWhistle twice, girls." },
    doc_after = { title = "The timeline wall: AFTER",
        text = "21 Jan 1926. Walked F. down to the valley path. Came home alone by the Sonnmatt: left at the chapel, water at the frozen trough, straight through the larches, rest at the hut. Then up to work.\n\nFeb 1926. My rooms.\n\nApr 1926. A letter. No.\n\nSep 1926. Ida." },
    doc_plates = { title = "The glass plates: \"If my words burn\"",
        text = "Copies on glass: the register's margin page.\n\nAurelius Wexham to J. Halder, April 1926, on his letterhead (a star over a wave): \"to book Suite 21 again in winter, and to have my man sent up to the linen floor for a small item my wife mislaid in January.\"\n\nMaren's statement: \"In February 1926 I found the Wexham necklace under the board of the linen room window seat, where only a guest who knew the dumbwaiter's top stop could have put it. I have left it there. Felix Brandt is innocent. M.H.\"" },
}

E.LETTERS = {
    "1. 21 January 1926. You walked me to the valley path and I didn't look back, because you told me not to. I looked back once. You were already climbing.",
    "2. February. I have work in a hotel in the city, carrying cases. Nobody here knows my name. That is restful.",
    "3. March. Don't tell your father anything. Not for me. Your name is worth more than mine.",
    "4. June. You write that you are going to the city for your lungs. Maren, I am not a fool. Write to me the moment.",
    "5. September. A girl. Ida. Two buttons from my old jacket, the one they took the braid off. One for her, one for you. So something of me goes with her.",
    "6. October. Tell them I was with you at the desk. I don't care what it costs me now. No. Don't. Your father would take the hotel from you. Keep quiet. Keep her safe. Keep the mountain.",
    "7. 1931. I am going over the sea. I will not write again; it is better. Keep your guard post. F.",
}

function E.doc_text(id)
    if id == "doc_letters" then
        local out = {}
        for i, l in ipairs(E.LETTERS) do
            if i ~= 6 or neo.flag.a2_letter6_back then out[#out + 1] = l end
        end
        if not neo.flag.a2_letter6_back then out[#out + 1] = "(Six letters, numbered by her. There is no number 6.)" end
        return table.concat(out, "\n")
    end
    return E.docs[id].text
end

-- What reading a document leads to, by its id.
E.on_read = {}

-- ── the documents, in the engine's reader: one sheet each; Felix's letters a page a letter ──
local SHEET = { 1040, 640 }
local PAPER, INK = { 239, 230, 207 }, { 42, 38, 34 }
local KIND = {
    doc_will = "file", doc_marks = "book", doc_up_grat = "book", doc_trailmap = "photo", doc_clipping = "newspaper",
    doc_affair = "book", doc_founder_letter = "letter", doc_register = "file", doc_letters = "letter", doc_photos = "photo",
    doc_adoption = "note", doc_tube_plan = "note", doc_after = "note", doc_plates = "file",
}
-- The register's margin notes, a paragraph a line; the lines Margo can note are spots that teach a fact.
local REGISTER_SPOTS = {
    ["23:00 Hr W."] = { id = "r2300", learn = "wexham_smoking" }, ["23:10 bell 21"] = { id = "r2310", learn = "bell_2310" },
    ["23:20 F. whistles"] = { id = "r2320", learn = "wexham_out" }, ["23:32 Hr W. back"] = { id = "r2332", learn = "wexham_back" },
    ["06:00 dumbwaiter"] = { id = "r0600", learn = "dumbwaiter_top" }, ["F. was with me"] = { id = "rdesk", learn = "felix_desk" },
}
local function register_paragraphs()
    local out = {}
    for line in (E.docs.doc_register.text .. "\n"):gmatch("(.-)\n") do
        if line ~= "" then
            local para = { text = line }
            for start, spot in pairs(REGISTER_SPOTS) do
                if line:sub(1, #start) == start then para.id, para.learn, para.label = spot.id, spot.learn, "Note it" end
            end
            out[#out + 1] = para
        end
    end
    return out
end

local function marks_page(d)
    for i, kind in ipairs(E.MARKS) do
        E.draw_mark(d, kind, 840, 66 + (i - 1) * 60, 44, { 192, 57, 43 }, PAPER)
        d.text(E.MARK_NAMES[kind], 890, 74 + (i - 1) * 60, 140, 40, 13, INK)
    end
end
local function photo_page(pic)
    return function(d)
        d.picture(pic, 750, 86, 260, 176)
        d.frame(750, 86, 260, 176, { 110, 88, 60 }, 2)
    end
end

local ids = {}
for id in pairs(E.docs) do ids[#ids + 1] = id end
table.sort(ids)
for _, id in ipairs(ids) do
    local d = E.docs[id]
    local page = { text = function() return E.doc_text(id) end, text_rect = { 30, 30, 980, 580 } }
    if d.picture then page.text_rect, page.draw = { 30, 30, 700, 580 }, photo_page(d.picture) end
    if d.marks then page.text_rect, page.draw = { 30, 30, 780, 580 }, marks_page end
    if id == "doc_register" then page.text = register_paragraphs() end
    local pages = { page }
    if id == "doc_letters" then
        pages = {}
        for i, letter in ipairs(E.LETTERS) do
            pages[#pages + 1] = { text = letter, text_rect = { 30, 30, 980, 580 }, text_size = 24,
                when = i == 6 and function() return neo.flag.a2_letter6_back end or nil }
        end
        pages[#pages + 1] = { text = "(Six letters, numbered by her. There is no number 6.)", text_rect = { 30, 30, 980, 580 }, text_size = 24,
            when = function() return not neo.flag.a2_letter6_back end }
    end
    neo.document(id, { title = d.title, kind = KIND[id], size = SHEET, paper = PAPER, text_color = INK, pages = pages,
        on_close = function() E.check() end })
end

-- Opens a document in the reader; the first reading sets its flag, and it is kept with the documents.
function E.read(id)
    local first = not neo.flag[id]
    neo.flag[id] = true
    neo.read(id)
    if E.on_read[id] then E.on_read[id](first) end
end

-- ── what Margo notes about 1926, and what she can work out from it (the notebook, a board of cards) ──
neo.notebook({ layout = "board", title = "Case board",
    categories = { { "clue", "The register" }, { "alibi", "Alibis" }, { "conclusion", "Worked out" } } })
neo.fact("wexham_smoking", { text = "23:00: Herr Wexham went to the smoking room and signed a chit.", about = "Aurelius Wexham" })
neo.fact("bell_2310", { text = "23:10: bell 21 rang again, the other flag. No order came.", about = "Suite 21" })
neo.fact("wexham_out", { text = "23:20: a telegram for Herr Wexham, but he had stepped out of the smoking room.", about = "Aurelius Wexham" })
neo.fact("wexham_back", { text = "23:32: Herr Wexham was back, and took the telegram himself.", about = "Aurelius Wexham" })
neo.fact("dumbwaiter_top", { text = "06:00: the dumbwaiter stood at the top. It sleeps at the kitchen.", about = "the dumbwaiter" })
neo.fact("felix_desk", { text = "Felix was at the desk with Maren from 22:50 until the alarm, but for 23:20.", category = "alibi", about = "Felix Brandt" })
neo.deduction("felix_cleared", { from = { "felix_desk", "bell_2310" },
    text = "Felix was downstairs when bell 21 rang at 23:10: someone else was in Suite 21.",
    say = "Felix was at the desk when 21 rang the second time. Somebody else was up there." })
neo.deduction("dumbwaiter_route", { from = { "wexham_out", "dumbwaiter_top" },
    text = "Herr Wexham slipped out of the smoking room, and by morning the dumbwaiter stood at the top: the necklace went up in it.",
    say = "He wasn't in the smoking room, and the dumbwaiter ended the night at the top. That's how it left the suite.",
    hint = "Where was Herr Wexham at 23:20, and where was the dumbwaiter at six?" })
neo.wrong_link({ "felix_desk", "wexham_back" }, "When Herr Wexham came back proves nothing about Felix.")
