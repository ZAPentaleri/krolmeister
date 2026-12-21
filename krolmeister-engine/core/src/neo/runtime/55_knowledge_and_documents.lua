-- Part of the Krolmeister Project (2019-2026).
-- Knowledge and documents.
--
-- Knowledge: facts the player has learned, kept apart from flags. A fact has an id, a short text, a category
-- (person, place, clue, motive, alibi, or the game's own), whom or what it is about, and where it was learned. Facts
-- are learned by steps (neo.learn), read by conditions (neo.knows), shown in an optional notebook (a tab of the
-- journal: people with their facts, or a board of cards), and combined by the player into deductions: the game names
-- which facts make which conclusion; a link the game does not name gives a reply.
--
-- Documents: readable things (letters, newspapers, files, books with pages, notes in handwriting). Each page is a
-- picture or text in the game's typefaces; the reader turns pages, zooms, pans, and shows a transcript of the page.
-- Spots on a page teach facts, set flags or say lines. Documents found are kept, listed in the journal (or the menu),
-- and opened from places, items and steps.
--
-- What the player has learned and kept is in the game's state (S.known, S.deduced, S.docs), so saves keep it.

-- ── definitions and the game's state ────────────────────────────────────────
R.knowledge = {
    facts = {}, fact_order = {}, deductions = {}, deduction_order = {}, wrong_links = {},
    settings = { notebook = false, layout = "people", announce = true, categories = nil, wrong = nil },
}
R.documents = { defs = {}, order = {}, settings = { list = "journal" } }

for k, v in pairs({
    notebook = "Notebook", documents = "Documents", link = "Link", clear = "Clear", deduced = "Worked out",
    link_wrong = "Those don't connect.", link_partial = "There's something to this, but not enough yet.",
    link_known = "I've already worked that out.", link_pick = "Pick two or more to link.",
    new_fact = "Noted", no_facts = "Nothing noted yet.", no_documents = "Nothing kept yet.", page = "Page",
    read_text = "Read", from = "From", zoom_in = "icon:add", zoom_out = "icon:minus",
    fact_person = "People", fact_place = "Places", fact_clue = "Clues", fact_motive = "Motives", fact_alibi = "Alibis",
    fact_conclusion = "Worked out", fact_other = "Notes",
}) do
    if R.default_texts[k] == nil then R.default_texts[k] = v end
end

do
    local KD, DD = R.knowledge, R.documents

    -- The state, made where an older save had none.
    local function ks()
        S.known = S.known or {}
        S.known_count = S.known_count or 0
        S.deduced = S.deduced or {}
        S.deduced_count = S.deduced_count or 0
        S.docs = S.docs or {}
        S.docs_count = S.docs_count or 0
        S.link_tries = S.link_tries or 0
        return S
    end
    R.knowledge_state = ks

    local function list_of(v)
        if type(v) == "string" then return { v } end
        if type(v) == "table" then return v end
        return {}
    end
    R.knowledge_list = list_of

    -- (A definition given as neo.x("id", {...}) or neo.x "id" {...}.)
    local function definer(add)
        return function(id, def)
            if def == nil then return function(d) return add(id, d) end end
            return add(id, def)
        end
    end

    local function add_fact(id, def)
        if type(id) ~= "string" then error("neo.fact needs an id", 3) end
        def = type(def) == "table" and def or { text = tostring(def or id) }
        def.id = id
        def.text = def.text or id
        def.category = def.category or "clue"
        if not KD.facts[id] then KD.fact_order[#KD.fact_order + 1] = id end
        KD.facts[id] = def
        return def
    end
    local function add_deduction(id, def)
        if type(id) ~= "string" or type(def) ~= "table" then error("neo.deduction needs an id and a table", 3) end
        def.id = id
        def.from = list_of(def.from)
        if not KD.deductions[id] then KD.deduction_order[#KD.deduction_order + 1] = id end
        KD.deductions[id] = def
        -- (Its conclusion, given as words alone, is a fact of its own, so that it can be linked again.)
        if def.learn == nil and def.text then
            def.learn = "deduction." .. id
            if not KD.facts[def.learn] then add_fact(def.learn, { text = def.text, category = def.category or "conclusion", about = def.about }) end
        end
        return def
    end
    local function add_document(id, def)
        if type(id) ~= "string" or type(def) ~= "table" then error("neo.document needs an id and a table", 3) end
        def.id = id
        if type(def.pages) ~= "table" or #def.pages == 0 then
            def.pages = { { picture = def.picture, text = def.text, heading = def.heading, spots = def.spots, read = def.read, draw = def.draw } }
        end
        if not DD.defs[id] then DD.order[#DD.order + 1] = id end
        DD.defs[id] = def
        return def
    end

    neo.fact = definer(add_fact)
    neo.deduction = definer(add_deduction)
    neo.document = definer(add_document)
    -- Wrong links with words of their own: neo.wrong_link({ "a", "b" }, "That's just a coincidence.").
    function neo.wrong_link(facts, text)
        KD.wrong_links[#KD.wrong_links + 1] = { facts = list_of(facts), say = text }
    end
    -- The notebook and its settings: neo.notebook{ layout = "people" | "board", title, announce, categories, wrong }.
    function neo.notebook(settings)
        KD.settings.notebook = true
        for k, v in pairs(type(settings) == "table" and settings or {}) do KD.settings[k] = v end
    end

    -- The manifest's "knowledge" and "documents", read as the runtime starts.
    local function each(v, f)
        if type(v) ~= "table" then return end
        if #v > 0 then
            for _, x in ipairs(v) do if type(x) == "table" and x.id then f(x.id, x) end end
        else
            local ids = {}
            for id in pairs(v) do ids[#ids + 1] = id end
            table.sort(ids)
            for _, id in ipairs(ids) do f(id, v[id]) end
        end
    end
    local mk = R.manifest.knowledge
    if type(mk) == "table" then
        each(mk.facts, add_fact)
        each(mk.deductions, function(id, d) add_deduction(id, R.copy(d)) end)
        for _, w in ipairs(type(mk.wrong_links) == "table" and mk.wrong_links or {}) do neo.wrong_link(w.facts, w.say) end
        if mk.notebook ~= nil and mk.notebook ~= false then
            neo.notebook(type(mk.notebook) == "table" and mk.notebook or {})
        end
        for _, k in ipairs({ "announce", "categories", "wrong" }) do if mk[k] ~= nil then KD.settings[k] = mk[k] end end
    end
    local md = R.manifest.documents
    if type(md) == "table" then
        each(md.docs, function(id, d) add_document(id, R.copy(d)) end)
        if md.list ~= nil then DD.settings.list = md.list end
    end

    -- ── where something is learned ──────────────────────────────────────────
    -- "kind:id": a document's page, a reply, a click place, an item, a conversation, a puzzle, a deduction, a scene.
    R.knowledge_source = nil
    local function with_source(source, f, ...)
        local was = R.knowledge_source
        R.knowledge_source = source
        local a, b = f(...)
        R.knowledge_source = was
        return a, b
    end
    function R.source_now()
        if R.knowledge_source then return R.knowledge_source end
        if R.reading then return "document:" .. R.reading.id .. "/" .. R.reading.page end
        if R.talk then return "conversation:" .. R.talk.id end
        if R.puzzle then return "puzzle:" .. tostring(R.puzzle.def.id or R.puzzle.kind) end
        return "scene:" .. tostring(S.scene)
    end
    -- Where a fact was learned, as words: its own `source`, else the document, person, place or puzzle.
    function R.source_words(id)
        local f, k = KD.facts[id], ks().known[id]
        if f and f.source then return R.value(f.source) end
        local src = k and k.source or ""
        local kind, rest = src:match("^(%a+):(.*)$")
        local first = rest and rest:match("^([^/]+)") or ""
        if kind == "document" then
            local d = DD.defs[first]
            return d and (d.title or first) or first
        elseif kind == "conversation" or kind == "reply" then
            local c = R.D.conversations[first]
            local who = c and c.with and R.character(c.with).name
            return (who and who ~= "") and who or first
        elseif kind == "place" then
            local sc = R.D.scenes[first]
            return sc and (sc.title or first) or first
        elseif kind == "scene" then
            local sc = R.D.scenes[rest]
            return sc and (sc.title or rest) or rest
        elseif kind == "puzzle" or kind == "item" then
            return (kind == "item" and R.item_name(rest)) or rest
        elseif kind == "deduction" then
            return R.say_text("deduced")
        end
        return src
    end

    -- ── facts ───────────────────────────────────────────────────────────────
    function neo.learn(id, source)
        if type(id) == "table" then
            local any = false
            for _, x in ipairs(id) do any = neo.learn(x, source) or any end
            return any
        end
        if type(id) ~= "string" then return false end
        local st = ks()
        if st.known[id] then return false end
        if not KD.facts[id] then R.log("no fact named " .. id .. " (learned all the same)") end
        st.known_count = st.known_count + 1
        local src = source or R.source_now()
        st.known[id] = { n = st.known_count, source = src, day = S.clock.day, minute = S.clock.minute }
        R.log("learned: " .. id .. " (" .. src .. ")")
        R.journal_news = true
        local f = KD.facts[id]
        if f and KD.settings.notebook and KD.settings.announce ~= false and f.notebook ~= false then
            R.knowledge_toast = { text = R.say_text("new_fact") .. ": " .. R.value(f.text), left = 3200 }
        end
        if f and f.on_learn then R.run(f.on_learn, f) end
        -- (Deductions the game makes by itself once their facts are all known.)
        for _, did in ipairs(KD.deduction_order) do
            local d = KD.deductions[did]
            if d.auto and not st.deduced[did] and R.deduction_ready(d) then neo.deduce(did) end
        end
        return true
    end
    function neo.knows(id)
        if type(id) == "table" then
            for _, x in ipairs(id) do if not neo.knows(x) then return false end end
            return true
        end
        return ks().known[id] ~= nil
    end
    function neo.forget(id)
        local st = ks()
        if st.known[id] then
            st.known[id] = nil
            R.log("forgot: " .. tostring(id))
        end
    end
    -- The facts known, in the order learned (a category given: only those).
    function neo.known(category)
        local st, out = ks(), {}
        for id, k in pairs(st.known) do
            local f = KD.facts[id]
            if category == nil or (f and f.category == category) then out[#out + 1] = { id = id, n = k.n } end
        end
        table.sort(out, function(a, b) return a.n < b.n end)
        for i, x in ipairs(out) do out[i] = x.id end
        return out
    end
    -- A fact as the game defined it, with when and where it was learned (nil fields while unknown).
    function neo.fact_info(id)
        local f, k = KD.facts[id], ks().known[id]
        local out = R.copy(f or { id = id, text = id })
        if k then
            out.known, out.order, out.source, out.day, out.minute = true, k.n, k.source, k.day, k.minute
            out.from = R.source_words(id)
        end
        return out
    end

    -- ── deductions ──────────────────────────────────────────────────────────
    function R.deduction_ready(d)
        if d.when and not R.value(d.when, d) then return false end
        for _, f in ipairs(d.from) do if not neo.knows(f) then return false end end
        return true
    end
    function neo.deduced(id) return ks().deduced[id] ~= nil end
    function neo.deduce(id)
        local d = KD.deductions[id]
        local st = ks()
        if not d or st.deduced[id] then return false end
        st.deduced_count = st.deduced_count + 1
        st.deduced[id] = st.deduced_count
        R.log("deduced: " .. id)
        R.set_flags(d.set)
        if d.learn then with_source("deduction:" .. id, neo.learn, d.learn) end
        if d.on_deduce then with_source("deduction:" .. id, R.run, d.on_deduce, d) end
        return true
    end

    local function set_of(list)
        local s, n = {}, 0
        for _, x in ipairs(list) do if not s[x] then s[x], n = true, n + 1 end end
        return s, n
    end
    local function same(a, an, list)
        local b, bn = set_of(list)
        if an ~= bn then return false end
        for k in pairs(a) do if not b[k] then return false end end
        return true
    end
    -- The player links facts: a deduction whose facts are exactly these is made; else a reply. Gives ok, the words
    -- and the deduction's id (if one was made or is near).
    function neo.link(facts)
        facts = list_of(facts)
        local chosen, n = set_of(facts)
        local st = ks()
        if n < 2 then return false, R.say_text("link_pick") end
        local text, near
        for _, id in ipairs(KD.deduction_order) do
            local d = KD.deductions[id]
            if same(chosen, n, d.from) and (not d.when or R.value(d.when, d)) then
                if st.deduced[id] then return false, R.say_text("link_known"), id end
                neo.deduce(id)
                local said = R.value(d.say or d.text)
                R.log("link: " .. table.concat(facts, "+") .. " -> " .. id)
                return true, said, id
            end
        end
        st.link_tries = st.link_tries + 1
        for _, w in ipairs(KD.wrong_links) do
            if same(chosen, n, w.facts) then text = R.value(w.say) break end
        end
        if not text then
            -- (Facts that are all part of one deduction, but not all of it: near; facts sharing one with it: its own
            -- words for a wrong link.)
            for _, id in ipairs(KD.deduction_order) do
                local d = KD.deductions[id]
                if not st.deduced[id] then
                    local from = set_of(d.from)
                    local inside, shared = true, 0
                    for k in pairs(chosen) do if from[k] then shared = shared + 1 else inside = false end end
                    if inside and shared == n then text, near = R.value(d.partial) or R.say_text("link_partial"), id break end
                    if shared > 0 and d.wrong and not text then text, near = R.value(d.wrong), id end
                end
            end
        end
        text = text or R.value(KD.settings.wrong) or R.say_text("link_wrong")
        R.log("link: " .. table.concat(facts, "+") .. " -> wrong")
        local d = near and KD.deductions[near]
        if d and d.on_wrong then R.run(d.on_wrong, d, facts) end
        return false, text, near
    end
    function neo.link_tries() return ks().link_tries end

    -- Hints from deductions: a deduction's `hint` is given once its facts are all known and it is not yet made.
    local base_hint_list = R.hint_list
    function R.hint_list()
        local list = base_hint_list()
        if R.puzzle and list ~= R.D.hints then return list end
        local extra = {}
        for _, id in ipairs(KD.deduction_order) do
            local d = KD.deductions[id]
            if d.hint and not neo.deduced(id) and R.deduction_ready(d) then
                extra[#extra + 1] = { id = "deduction:" .. id, steps = type(d.hint) == "table" and d.hint or nil, text = type(d.hint) ~= "table" and d.hint or nil }
            end
        end
        if #extra == 0 then return list end
        local out = {}
        for _, h in ipairs(list) do out[#out + 1] = h end
        for _, h in ipairs(extra) do out[#out + 1] = h end
        return out
    end

    -- ── learning from places, replies and conversation parts (their `learn`), with where it was learned ──
    local base_fix_place = R.fix_place
    function R.fix_place(p, i)
        base_fix_place(p, i)
        if p.read and not p.on_click then
            local doc = p.read
            p.on_click = function() neo.read(doc) end
            p.pointer = p.pointer or "zoom"
        end
        return p
    end
    local base_click_place = R.click_place
    function R.click_place(p)
        local src = "place:" .. tostring(S.scene) .. "/" .. tostring(p.id)
        local held = S.hand
        if R.trace then R.log("click: " .. tostring(S.scene) .. "/" .. tostring(p.id)) end
        with_source(src, base_click_place, p)
        if p.learn and not held then with_source(src, neo.learn, list_of(R.value(p.learn, p))) end
    end
    local base_choose_reply = R.choose_reply
    function R.choose_reply(n)
        local t = R.talk
        local shown = t and t.phase == "replies" and R.visible_replies(t.conv.nodes[t.node])[n]
        if not shown then return base_choose_reply(n) end
        local src = "reply:" .. shown.key
        if R.trace then R.log("replied: " .. shown.key) end
        with_source(src, base_choose_reply, n)
        if shown.reply.learn then with_source(src, neo.learn, list_of(shown.reply.learn)) end
    end
    local base_talk_enter = R.talk_enter
    function R.talk_enter(name)
        local t = R.talk
        local node = t and name and t.conv.nodes and t.conv.nodes[name]
        local src = t and ("conversation:" .. t.id .. "/" .. tostring(name)) or nil
        if not src then return base_talk_enter(name) end
        with_source(src, base_talk_enter, name)
        if node and node.learn then with_source(src, neo.learn, list_of(node.learn)) end
    end
    -- (With the test tools' trace on, the log says each conversation begun, place clicked and reply chosen.)
    local base_talk = neo.talk
    function neo.talk(id, node)
        if R.trace then R.log("talk: " .. tostring(id)) end
        return base_talk(id, node)
    end
    local base_click_item = R.click_item
    function R.click_item(item) with_source("item:" .. tostring(item), base_click_item, item) end
    -- An item that is a document (`read`): a click on it in the bar reads it.
    local base_item = neo.item
    neo.item = function(id, def)
        if def == nil then return function(d) return neo.item(id, d) end end
        if type(def) == "table" and def.read and not def.activate then
            local doc = def.read
            def.activate = function() neo.read(doc) end
        end
        return base_item(id, def)
    end
end

-- ── documents ───────────────────────────────────────────────────────────────
neo.documents = {}
do
    local DD = R.documents
    local ks = R.knowledge_state

    local function keep(id)
        local st = ks()
        if st.docs[id] then return false end
        st.docs_count = st.docs_count + 1
        st.docs[id] = { n = st.docs_count, page = 1, read = {} }
        R.log("document: " .. id)
        R.journal_news = true
        return true
    end
    function neo.documents.give(id) return keep(id) end
    function neo.documents.has(id) return ks().docs[id] ~= nil end
    function neo.documents.take(id) ks().docs[id] = nil end
    function neo.documents.list()
        local out = {}
        for id, d in pairs(ks().docs) do out[#out + 1] = { id = id, n = d.n } end
        table.sort(out, function(a, b) return a.n < b.n end)
        for i, x in ipairs(out) do out[i] = x.id end
        return out
    end
    -- Whether a page was read (any page, without one).
    function neo.documents.read(id, page)
        local d = ks().docs[id]
        if not d then return false end
        if page then return d.read[page] == true end
        return next(d.read) ~= nil
    end
    -- Where the kept list is shown: "journal" (a tab), "menu" (an entry), "both", or false.
    function neo.documents.options(o)
        for k, v in pairs(type(o) == "table" and o or {}) do DD.settings[k] = v end
    end

    -- The pages a document shows now (a page's `when` false leaves it out).
    function R.doc_pages(def)
        local out = {}
        for i, pg in ipairs(def.pages) do
            if not pg.when or R.value(pg.when, def) then out[#out + 1] = { page = pg, n = i } end
        end
        if #out == 0 then out[1] = { page = def.pages[1] or {}, n = 1 } end
        return out
    end

    -- Opens the reader at a page (the first, or the last one read). A document read is kept, unless keep = false.
    R.reading = nil
    function neo.read(id, page)
        local def = DD.defs[id]
        if not def then
            R.log("no document named " .. tostring(id))
            return false
        end
        if def.keep ~= false then keep(id) end
        local st = ks().docs[id]
        local pages = R.doc_pages(def)
        local at = math.max(1, math.min(page or (def.remember_page and st and st.page) or 1, #pages))
        R.reading = { id = id, page = at, zoom = 1, cx = 0.5, cy = 0.5, transcript = false, from = R.reading_from }
        R.reading_from = nil
        R.doc_turned(def, at)
        if def.on_open then R.run(def.on_open, def) end
        return true
    end
    function neo.reading()
        if not R.reading then return nil end
        return R.reading.id, R.reading.page
    end
    function neo.close_document()
        local r = R.reading
        if not r then return end
        R.reading = nil
        R.log("closed: " .. r.id)
        local def = DD.defs[r.id]
        if def and def.on_close then R.run(def.on_close, def) end
        if r.from == "journal" and not R.reading then R.panel, R.journal_tab = "journal", "documents" end
    end
    function R.doc_turned(def, at)
        local r = R.reading
        r.page, r.zoom, r.cx, r.cy = at, 1, 0.5, 0.5
        local entry = R.doc_pages(def)[at]
        local st = ks().docs[def.id]
        if st then
            st.page = at
            st.read[entry.n] = true
        end
        R.log("reading: " .. def.id .. " page " .. at)
        if def.on_page then R.run(def.on_page, def, at) end
    end
    function neo.turn_page(by)
        local r = R.reading
        if not r then return end
        local def = DD.defs[r.id]
        local n = #R.doc_pages(def)
        local at = math.max(1, math.min(n, r.page + (by or 1)))
        if at ~= r.page then R.doc_turned(def, at) end
    end

    -- Reading counts as busy, as a puzzle does: what waits for the player to be free waits for the reader too.
    local base_busy = neo.busy
    function neo.busy() return base_busy() or R.reading ~= nil end

    -- A click on a spot of a page.
    function R.doc_spot(def, entry, spot)
        local src = "document:" .. def.id .. "/" .. entry.n
        local was = R.knowledge_source
        R.knowledge_source = src
        R.log("spot: " .. def.id .. "/" .. tostring(spot.id))
        if spot.learn then neo.learn(R.knowledge_list(R.value(spot.learn, spot))) end
        R.set_flags(spot.set)
        if spot.say then
            if type(spot.say) == "table" then neo.say(spot.say[1] or spot.say.who, spot.say[2] or spot.say.text) else neo.say("player", R.value(spot.say, spot)) end
        end
        if spot.on_click then R.run(spot.on_click, def, spot) end
        R.knowledge_source = was
        if spot.read then
            R.reading_from = R.reading and R.reading.from
            neo.read(spot.read)
        end
    end
end

-- ── the reader ──────────────────────────────────────────────────────────────
do
    local DD = R.documents
    local LEVELS = { 1, 1.5, 2, 3 }

    -- Text in one of the game's typefaces (its kind: "arial", "arial-bold", or one the manifest's "fonts" names).
    local function ktext(s, x, y, w, h, size, color, ax, ay, kind, wrap, measure)
        local c = R.color(color or "ink")
        return host.text(tostring(s), x, y, w, h, size, c[1], c[2], c[3], c[4], ax or -1, ay or -1, kind or "arial", wrap ~= false, measure and true or false)
    end
    R.knowledge_text = ktext

    -- A page's own size: its `size`, the document's, else its picture's, else 850 by 1100.
    local function page_size(def, pg)
        local s = pg.size or def.size
        if type(s) == "table" and s[1] and s[2] then return s[1], s[2] end
        if pg.picture then
            local w, h = R.picture_size(pg.picture)
            if w then return w, h end
        end
        return 850, 1100
    end

    -- The largest size (of those tried) that fits the text in the box.
    -- (A page's text: one block of words, or paragraphs, each words or a table with its words in `text`.)
    local function paragraphs(body)
        if type(body) ~= "table" then return { { text = tostring(body or "") } } end
        local out = {}
        for _, x in ipairs(body) do out[#out + 1] = type(x) == "table" and x or { text = tostring(x) } end
        return out
    end
    local function text_height(paras, w, size, kind)
        local total = 0
        for i, para in ipairs(paras) do
            total = total + ktext(R.value(para.text) or "", 0, 0, w, 100000, size, "ink", -1, -1, kind, true, true) + (i > 1 and math.floor(size * 0.6) or 0)
        end
        return total
    end
    local function fitted_size(paras, w, h, kind, want)
        if want then return want end
        for _, size in ipairs({ 30, 27, 24, 22, 20, 18, 16, 15, 14, 13, 12, 11 }) do
            if text_height(paras, w, size, kind) <= h then return size end
        end
        return 11
    end
    -- Every spot of a page: its own, and its paragraphs that have an id.
    function R.page_spots(pg)
        local out = {}
        for _, spot in ipairs(pg.spots or {}) do out[#out + 1] = spot end
        if type(pg.text) == "table" then
            for _, para in ipairs(pg.text) do if type(para) == "table" and para.id then out[#out + 1] = para end end
        end
        return out
    end

    -- Drawing in a page's own points (a page's `draw(d, page)`): as neo.draw, scaled to where the page lies.
    local function page_drawer(ox, oy, s)
        local function P(x, y) return ox + x * s, oy + y * s end
        local d = {}
        function d.fill(x, y, w, h, color) local a, b = P(x, y) R.fill(a, b, w * s, h * s, color) end
        function d.frame(x, y, w, h, color, t) local a, b = P(x, y) R.frame(a, b, w * s, h * s, math.max(1, (t or 2) * s), color) end
        function d.line(x1, y1, x2, y2, color, t)
            local a, b = P(x1, y1)
            local c, e = P(x2, y2)
            R.line(a, b, c, e, math.max(1, (t or 2) * s), color)
        end
        function d.circle(x, y, r, color, filled) local a, b = P(x, y) R.ellipse(a, b, r * s, r * s, filled ~= false, math.max(1, 2 * s), color) end
        function d.poly(points, color, filled, t)
            local pts = {}
            for i = 1, #points, 2 do pts[i], pts[i + 1] = P(points[i], points[i + 1]) end
            R.poly(pts, filled ~= false, math.max(1, (t or 2) * s), color)
        end
        function d.text(str, x, y, w, h, size, color, align, kind)
            local a, b = P(x, y)
            return ktext(str, a, b, w * s, h * s, (size or 16) * s, color or "ink", align or -1, -1, kind or "arial", true) / s
        end
        function d.picture(name, x, y, w, h, opts) local a, b = P(x, y) return R.picture(name, a, b, w and w * s, h and h * s, opts) end
        function d.icon(kind, x, y, size, color) local a, b = P(x, y) R.sketch.icon(kind, a, b, size * s, color) end
        d.scale = s
        return d
    end

    local function button(key, x, y, w, h, label, act, disabled)
        R.panel_button(key, x, y, w, h, label, act, disabled)
    end

    -- The reader, over the scene's part (drawn after the puzzle, under captions).
    function R.draw_reader()
        local r = R.reading
        if not r then return end
        local def = DD.defs[r.id]
        if not def then R.reading = nil return end
        local a = R.area
        local input = R.input or {}
        local pages = R.doc_pages(def)
        r.page = math.max(1, math.min(r.page, #pages))
        local entry = pages[r.page]
        local pg = entry.page
        local T = R.theme
        R.target({ key = "reader", x = a.x, y = a.y, w = a.w, h = a.h, pointer = "arrow", act = function() end,
            right = function() neo.close_document() end })
        R.fill(a.x, a.y, a.w, a.h, def.backdrop or { T.ground[1], T.ground[2], T.ground[3], 240 })
        local title = R.value(def.title) or r.id
        R.text(title, a.x + 20, a.y + 6, a.w - 40, 28, T.text_title, T.mark, 0, -1, true, false)
        -- (The view: between the title and the controls, the page fitted to it, then zoomed about its middle.)
        local vx, vy, vw, vh = a.x + 20, a.y + 40, a.w - 40, a.h - 40 - 56
        local pw, ph = page_size(def, pg)
        local fit = math.min(vw / pw, vh / ph)
        local s = fit * r.zoom
        local dw, dh = pw * s, ph * s
        -- (Zoomed in, the middle of the view shows the point cx, cy of the page; out, the page sits in the middle.)
        local ox, oy
        if dw <= vw then ox = vx + (vw - dw) / 2 else
            r.cx = math.max(vw / 2 / dw, math.min(1 - vw / 2 / dw, r.cx))
            ox = vx + vw / 2 - r.cx * dw
        end
        if dh <= vh then oy = vy + (vh - dh) / 2 else
            r.cy = math.max(vh / 2 / dh, math.min(1 - vh / 2 / dh, r.cy))
            oy = vy + vh / 2 - r.cy * dh
        end
        host.clip(vx, vy, vw, vh)
        local paper = pg.paper or def.paper or T.page
        local pictured = pg.picture and R.picture(pg.picture, ox, oy, dw, dh)
        if not pictured then
            R.fill(ox, oy, dw, dh, paper)
            R.frame(ox, oy, dw, dh, math.max(1, 2 * s), T.page_line)
            if pg.picture and not pg.text then
                R.sketch.icon(def.icon or "paper", ox + dw / 2 - 40 * s, oy + dh / 2 - 40 * s, 80 * s, T.page_muted)
            end
        end
        local margin = pg.margin or def.margin or 56
        local kind = pg.font or def.font or T.font
        local color = pg.color or def.text_color or T.page_text
        local top = margin
        if pg.heading then
            local hs = pg.heading_size or def.heading_size or 30
            local hh = ktext(R.value(pg.heading), 0, 0, pw - 2 * margin, 10000, hs, color, -1, -1, pg.heading_font or def.heading_font or kind, true, true)
            ktext(R.value(pg.heading), ox + margin * s, oy + top * s, (pw - 2 * margin) * s, hh * s + 4, hs * s, color, pg.align or 0, -1, pg.heading_font or def.heading_font or kind, true)
            top = top + hh + 18
        end
        -- (The words: in the page's text box (`text_rect`), else within its margins under the heading; a paragraph with
        -- an id is a spot of its own, its box where it is laid.)
        local placed = {}
        if pg.text then
            local paras = paragraphs(R.value(pg.text, def))
            local tr = pg.text_rect or def.text_rect
            local bx, by0, bw, bh = margin, top, pw - 2 * margin, ph - top - margin
            if type(tr) == "table" then bx, by0, bw, bh = tr[1], tr[2], tr[3], tr[4] end
            local size = fitted_size(paras, bw, bh, kind, pg.text_size or def.text_size)
            local ty = by0
            for i, para in ipairs(paras) do
                if i > 1 then ty = ty + math.floor(size * 0.6) end
                local words = R.value(para.text) or ""
                local th = ktext(words, 0, 0, bw, 100000, size, "ink", -1, -1, kind, true, true)
                ktext(words, ox + bx * s, oy + ty * s, bw * s, th * s + 2, size * s, para.color or color, pg.align or -1, -1, para.font or kind, true)
                if para.id then placed[para] = { bx - 4, ty - 2, bw + 8, th + 4 } end
                ty = ty + th
            end
        end
        if pg.draw then R.run(pg.draw, page_drawer(ox, oy, s), pg, def) end
        -- (Spots: a page's places to click, in the page's own points.)
        for _, spot in ipairs(R.page_spots(pg)) do
            if not spot.when or R.value(spot.when, spot) then
                local rect = placed[spot] or spot.rect or { spot.x or 0, spot.y or 0, spot.w or 0, spot.h or 0 }
                local sx, sy, sw, sh = ox + rect[1] * s, oy + rect[2] * s, rect[3] * s, rect[4] * s
                local cx0, cy0 = math.max(sx, vx), math.max(sy, vy)
                local cx1, cy1 = math.min(sx + sw, vx + vw), math.min(sy + sh, vy + vh)
                if cx1 > cx0 and cy1 > cy0 then
                    R.target({ key = "doc:spot:" .. tostring(spot.id), x = cx0, y = cy0, w = cx1 - cx0, h = cy1 - cy0, pointer = spot.pointer or "look",
                        label = spot.label, act = function() R.doc_spot(def, entry, spot) end })
                    -- (A spot shows as a faint mark under the pointer, unless the document says "never" or "always".)
                    local show = spot.show or def.show_spots or "hover"
                    local hovered = input.x and input.x >= cx0 and input.x < cx1 and input.y >= cy0 and input.y < cy1
                    if show == "always" or (show == "hover" and hovered) then
                        R.fill(cx0, cy0, cx1 - cx0, cy1 - cy0, { T.mark[1], T.mark[2], T.mark[3], hovered and 64 or 36 })
                    end
                    if R.graybox() then
                        R.frame(sx, sy, sw, sh, 1, T.graybox)
                        local _, widest = R.measure(tostring(spot.id), 300, T.text_small)
                        R.ui.veil(sx + 1, sy + 1, math.floor((widest or 30) + 8), T.text_small + 4)
                        R.text(tostring(spot.id), sx + 5, sy + 1, 300, T.text_small + 4, T.text_small, T.graybox, -1, 0, false, false)
                    end
                end
            end
        end
        -- (The transcript: the page's words to read, for a page in pictures or a hand hard to read.)
        if r.transcript then
            local words = R.value(pg.read or def.read, def)
            if not words and pg.text then
                local parts = {}
                for _, para in ipairs(paragraphs(R.value(pg.text, def))) do parts[#parts + 1] = R.value(para.text) or "" end
                words = table.concat(parts, "\n\n")
            end
            words = words or ""
            if pg.heading and not pg.read then words = R.value(pg.heading) .. "\n\n" .. words end
            local tw = math.min(vw - 40, 760)
            local tx = vx + (vw - tw) / 2
            local th = math.min(vh - 20, R.measure(words, tw - 32, T.text_body) + 32)
            local ty = vy + vh - th - 10
            R.ui.box(tx, ty, tw, th, T.radius_panel, T.page, T.page_line, T.line_thick)
            ktext(words, tx + 16, ty + 16, tw - 32, th - 32, T.text_body, T.page_text, -1, -1, T.font, true)
        end
        host.clip(a.x, a.y, a.w, a.h)
        -- (Dragging a zoomed page moves it; the click that ends a drag clicks nothing.)
        local over = input.x and input.x >= vx and input.x < vx + vw and input.y >= vy and input.y < vy + vh
        if input.pressed and over then r.drag = { x = input.x, y = input.y, cx = r.cx, cy = r.cy, moved = false } end
        if r.drag and input.down and r.zoom > 1 then
            local dx, dy = input.x - r.drag.x, input.y - r.drag.y
            if math.abs(dx) + math.abs(dy) > 6 then r.drag.moved = true end
            if r.drag.moved then
                r.cx = r.drag.cx - dx / math.max(1, dw)
                r.cy = r.drag.cy - dy / math.max(1, dh)
            end
        end
        if input.released and r.drag then
            if r.drag.moved then R.release_taken = true end
            r.drag = nil
        end
        local wheel = input.wheel or 0
        if wheel ~= 0 and over then R.doc_zoom(wheel > 0 and 1 or -1) end
        -- (The controls, along the bottom.)
        local by = a.y + a.h - 46
        local mid = a.x + math.floor(a.w / 2)
        button("doc:previous", mid - 150, by, 44, 34, "icon:left", function() neo.turn_page(-1) end, r.page <= 1)
        R.text(R.say_text("page") .. " " .. r.page .. " / " .. #pages, mid - 100, by, 200, 34, T.text_body, T.text, 0, 0, false, false)
        button("doc:next", mid + 106, by, 44, 34, "icon:right", function() neo.turn_page(1) end, r.page >= #pages)
        button("doc:zoom_out", a.x + 20, by, 44, 34, R.say_text("zoom_out"), function() R.doc_zoom(-1) end, r.zoom <= LEVELS[1])
        button("doc:zoom_in", a.x + 70, by, 44, 34, R.say_text("zoom_in"), function() R.doc_zoom(1) end, r.zoom >= LEVELS[#LEVELS])
        button("doc:read", a.x + 124, by, 90, 34, R.say_text("read_text"), function() r.transcript = not r.transcript end)
        button("doc:close", a.x + a.w - 130, by, 110, 34, R.say_text("back"), function() neo.close_document() end)
        -- (Keys: the arrows turn pages, + and - zoom, Escape closes; Escape is taken so the menu does not open.)
        local keys = input.keys or {}
        for i = #keys, 1, -1 do
            local k = keys[i]
            if k == 37 then neo.turn_page(-1) elseif k == 39 then neo.turn_page(1)
            elseif k == 187 or k == 107 then R.doc_zoom(1) elseif k == 189 or k == 109 then R.doc_zoom(-1)
            elseif k == 27 and not R.panel then
                neo.close_document()
                table.remove(keys, i)
            end
        end
    end

    function R.doc_zoom(by)
        local r = R.reading
        if not r then return end
        local at = 1
        for i, z in ipairs(LEVELS) do if math.abs(z - r.zoom) < 0.01 then at = i end end
        -- (Zooming in from the whole page starts at its top, where reading starts.)
        if at == 1 and by > 0 then r.cy = 0 end
        r.zoom = LEVELS[math.max(1, math.min(#LEVELS, at + by))]
    end

    local base_draw_puzzle = R.draw_puzzle
    function R.draw_puzzle()
        base_draw_puzzle()
        if R.reading then R.draw_reader() end
    end
end

-- ── the notebook and the documents kept: tabs of the journal ────────────────
do
    local KD, DD = R.knowledge, R.documents
    local ks = R.knowledge_state
    local ktext = R.knowledge_text
    local DEFAULT_CATEGORIES = { "person", "place", "clue", "motive", "alibi" }
    R.notebook_selected = {}
    R.notebook_page = 1
    R.notebook_message = nil
    R.documents_page = 1

    local function categories()
        local out, seen = {}, {}
        local given = KD.settings.categories
        for _, c in ipairs(type(given) == "table" and given or DEFAULT_CATEGORIES) do
            local id, name = c, nil
            if type(c) == "table" then id, name = c[1] or c.id, c[2] or c.name end
            out[#out + 1] = { id = id, name = name or R.say_text("fact_" .. id) }
            seen[id] = true
        end
        for _, fid in ipairs(KD.fact_order) do
            local cat = KD.facts[fid].category
            if not seen[cat] and cat ~= "conclusion" then
                out[#out + 1] = { id = cat, name = R.say_text("fact_" .. cat) ~= "fact_" .. cat and R.say_text("fact_" .. cat) or cat }
                seen[cat] = true
            end
        end
        if not seen.conclusion then out[#out + 1] = { id = "conclusion", name = R.say_text("fact_conclusion") } end
        return out
    end

    -- The facts the notebook shows, in the order learned.
    local function shown_facts()
        local out = {}
        for _, id in ipairs(neo.known()) do
            local f = KD.facts[id]
            if not (f and f.notebook == false) then out[#out + 1] = id end
        end
        return out
    end
    local function category_of(id)
        local f = KD.facts[id]
        return f and f.category or "clue"
    end
    local function about_name(about)
        if about == nil then return nil end
        local ch = R.D.characters[about] or (type(R.manifest.characters) == "table" and R.manifest.characters[about])
        if ch or about == "player" then return R.character(about).name end
        local sc = R.D.scenes[about]
        if sc and sc.title then return sc.title end
        return tostring(about)
    end

    local function link_now()
        local ids = {}
        for _, id in ipairs(shown_facts()) do if R.notebook_selected[id] then ids[#ids + 1] = id end end
        local ok, text, did = neo.link(ids)
        local who = R.character("player")
        R.notebook_message = { text = text, ok = ok, who = who.name }
        if ok then
            R.notebook_selected = {}
            -- (A deduction made is said too, heard once the journal closes; a wrong link's answer stays on the page.)
            if text and text ~= "" then neo.say("player", text) end
        end
    end
    local function toggle(id)
        R.notebook_selected[id] = not R.notebook_selected[id] or nil
        R.notebook_message = nil
    end
    local function linking() return #KD.deduction_order > 0 end

    -- Rows laid in columns: each row { h, draw(x, y, w), key, id }; gives the pages.
    local function paginate(rows, columns, top, bottom)
        local page, col, at = 1, 1, top
        for _, row in ipairs(rows) do
            if at + row.h > bottom and at > top then
                col = col + 1
                at = top
                if col > columns then page, col = page + 1, 1 end
            end
            row.page, row.col, row.y = page, col, at
            at = at + row.h
        end
        return page
    end

    local function draw_paging(key, x, y, w, h, page, last, set)
        if last <= 1 then return end
        R.text(page .. " / " .. last, x, y + h - 42, w, 30, 14, "ink", 0, 0, false, false)
        R.panel_button(key .. ":previous", x + w / 2 - 110, y + h - 42, 40, 30, "<", function() set(page - 1) end, page <= 1)
        R.panel_button(key .. ":next", x + w / 2 + 70, y + h - 42, 40, 30, ">", function() set(page + 1) end, page >= last)
    end

    -- The notebook as people (each one's facts under their name) and the other facts by category.
    local function people_rows(w)
        local rows, groups, order = {}, {}, {}
        local function group(key, name)
            if not groups[key] then groups[key] = { name = name, facts = {} } order[#order + 1] = key end
            return groups[key]
        end
        local cats = categories()
        for _, c in ipairs(cats) do if c.id ~= "person" then group("cat:" .. c.id, c.name) end end
        local people = {}
        for _, id in ipairs(shown_facts()) do
            local f = KD.facts[id] or {}
            local cat = category_of(id)
            local g
            if f.about ~= nil and cat ~= "conclusion" then
                if not groups["about:" .. f.about] then people[#people + 1] = f.about end
                g = group("about:" .. f.about, about_name(f.about))
            else
                g = group("cat:" .. cat, R.say_text("fact_" .. cat) ~= "fact_" .. cat and R.say_text("fact_" .. cat) or cat)
            end
            g.facts[#g.facts + 1] = id
        end
        -- (People first, in the order first met; then the categories, conclusions last.)
        local keys = {}
        for _, p in ipairs(people) do keys[#keys + 1] = "about:" .. p end
        for _, k in ipairs(order) do if k:sub(1, 4) == "cat:" then keys[#keys + 1] = k end end
        for _, k in ipairs(keys) do
            local g = groups[k]
            if #g.facts > 0 then
                rows[#rows + 1] = { h = 30, heading = g.name }
                for _, id in ipairs(g.facts) do
                    local text = R.value((KD.facts[id] or {}).text or id)
                    local from = R.source_words(id)
                    local th = R.measure(text, w - 40, 15) + ((from and from ~= "") and 17 or 0)
                    rows[#rows + 1] = { h = th + 10, id = id, text = text, from = from }
                end
                rows[#rows + 1] = { h = 8 }
            end
        end
        return rows
    end

    local function draw_people(x, y, w, h)
        local T = R.theme
        local cols = 2
        local colW = math.floor((w - 48 - 24) / cols)
        local rows = people_rows(colW)
        local top, bottom = y + 56, y + h - 96
        local last = paginate(rows, cols, top, bottom)
        R.notebook_page = math.max(1, math.min(R.notebook_page, last))
        local mx, my = R.input.x, R.input.y
        for _, row in ipairs(rows) do
            if row.page == R.notebook_page then
                local rx = x + 24 + (row.col - 1) * (colW + 24)
                if row.heading then
                    R.text(row.heading, rx, row.y + 4, colW, 24, T.text_body + 1, T.page_line, -1, -1, true, false)
                    R.line(rx, row.y + 27, rx + colW, row.y + 27, T.line_thin, T.page_line)
                elseif row.id then
                    local sel = R.notebook_selected[row.id]
                    local over = mx >= rx and mx < rx + colW and my >= row.y and my < row.y + row.h
                    if sel then R.ui.box(rx, row.y, colW, row.h - 2, T.radius_control, T.page_tab, T.mark, T.line_thick)
                    elseif over and linking() then R.ui.box(rx, row.y, colW, row.h - 2, T.radius_control, T.page_tab) end
                    R.ellipse(rx + 10, row.y + 11, 3, 3, true, 1, category_of(row.id) == "conclusion" and T.success or T.page_line)
                    local th = R.text(row.text, rx + 22, row.y + 3, colW - 26, row.h, T.text_reply, T.page_text, -1, -1, false, true)
                    if row.from and row.from ~= "" then
                        R.text(R.say_text("from") .. ": " .. row.from, rx + 22, row.y + 4 + th, colW - 26, 16, T.text_small, T.page_muted, -1, -1, false, false)
                    end
                    if linking() then
                        local id = row.id
                        R.target({ key = "fact:" .. id, x = rx, y = row.y, w = colW, h = row.h - 2, pointer = "use", act = function() toggle(id) end })
                    end
                end
            end
        end
        if #rows == 0 then R.text(R.say_text("no_facts"), x + 24, top, w - 48, 24, T.text_body, T.page_muted, -1, -1, false, true) end
        draw_paging("notebook", x, y, w, h, R.notebook_page, last, function(n) R.notebook_page = n end)
    end

    -- The notebook as a board: a column of cards for each category, conclusions joined by threads to their facts.
    local function draw_board(x, y, w, h)
        local T = R.theme
        local top, bottom = y + 56, y + h - 96
        R.ui.box(x + 16, top - 6, w - 32, bottom - top + 12, T.radius_panel, T.page_tab, T.page_line, T.line_thick)
        local cats = {}
        local facts = shown_facts()
        local byCat = {}
        for _, id in ipairs(facts) do
            local c = category_of(id)
            byCat[c] = byCat[c] or {}
            byCat[c][#byCat[c] + 1] = id
        end
        for _, c in ipairs(categories()) do if byCat[c.id] then cats[#cats + 1] = c end end
        if #cats == 0 then
            R.text(R.say_text("no_facts"), x + 32, top + 8, w - 64, 24, T.text_body, T.page_muted, -1, -1, false, true)
            return
        end
        local per = math.min(#cats, 5)
        local colW = math.floor((w - 48 - (per - 1) * 12) / per)
        -- (Cards: as many columns as categories, five to a page.)
        local cards, at = {}, {}
        local lastPage = 1
        for ci, c in ipairs(cats) do
            local page = math.floor((ci - 1) / 5) + 1
            local col = (ci - 1) % 5
            lastPage = math.max(lastPage, page)
            local cx = x + 24 + col * (colW + 12)
            local cy = top + 26
            if page == R.notebook_page then R.text(c.name, cx, top, colW, 22, T.text_body, T.page_text, 0, -1, true, false) end
            for _, id in ipairs(byCat[c.id]) do
                local text = R.value((KD.facts[id] or {}).text or id)
                local th = math.min(110, R.measure(text, colW - 16, 13) + 14)
                if cy + th > bottom then
                    page = page + 1
                    lastPage = math.max(lastPage, page)
                    cy = top + 26
                end
                cards[#cards + 1] = { id = id, x = cx, y = cy, w = colW, h = th, text = text, page = page }
                at[id] = cards[#cards]
                cy = cy + th + 8
            end
        end
        R.notebook_page = math.max(1, math.min(R.notebook_page, lastPage))
        -- (Threads first, under the cards: from each fact of a deduction made to its conclusion.)
        for _, did in ipairs(KD.deduction_order) do
            local d = KD.deductions[did]
            local to = d.learn and at[d.learn]
            if neo.deduced(did) and to and to.page == R.notebook_page then
                for _, f in ipairs(d.from) do
                    local from = at[f]
                    if from and from.page == R.notebook_page then
                        R.line(from.x + from.w / 2, from.y + from.h / 2, to.x + to.w / 2, to.y + to.h / 2, T.line_thick, T.danger)
                    end
                end
            end
        end
        local mx, my = R.input.x, R.input.y
        for _, card in ipairs(cards) do
            if card.page == R.notebook_page then
                local sel = R.notebook_selected[card.id]
                local over = mx >= card.x and mx < card.x + card.w and my >= card.y and my < card.y + card.h
                local conclusion = category_of(card.id) == "conclusion"
                R.ui.box(card.x, card.y, card.w, card.h, T.radius_control, T.page, sel and T.mark or (over and linking() and T.accent or T.page_line),
                    sel and T.line_thick + 1 or T.line_thin)
                if conclusion then R.fill(card.x + 1, card.y + 1, 4, card.h - 2, T.success) end
                R.ellipse(card.x + card.w / 2, card.y + 4, 4, 4, true, 1, sel and T.mark or T.danger)
                R.text(card.text, card.x + 10, card.y + 8, card.w - 18, card.h - 10, T.text_small, T.page_text, -1, -1, false, true)
                if linking() then
                    local id = card.id
                    R.target({ key = "fact:" .. id, x = card.x, y = card.y, w = card.w, h = card.h, pointer = "use", act = function() toggle(id) end })
                end
            end
        end
        draw_paging("notebook", x, y, w, h, R.notebook_page, lastPage, function(n) R.notebook_page = n end)
    end

    function R.draw_notebook(x, y, w, h)
        -- (A game loaded or begun again: nothing picked, no answer left over.)
        if R.notebook_state ~= S then R.notebook_state, R.notebook_selected, R.notebook_message, R.notebook_page = S, {}, nil, 1 end
        if KD.settings.layout == "board" then draw_board(x, y, w, h) else draw_people(x, y, w, h) end
        -- (Linking: what was chosen, the last link's answer, and the buttons.)
        if linking() then
            local ly = y + h - 86
            local n = 0
            for id in pairs(R.notebook_selected) do if neo.knows(id) then n = n + 1 end end
            local m = R.notebook_message
            if m and m.text then
                local who = (m.who and m.who ~= "") and (m.who .. ": ") or ""
                R.ui.notice(x + 24, ly - 2, w - 310, 36, who .. m.text, m.ok and "success" or "danger", R.theme.text_reply)
            end
            R.panel_button("notebook:clear", x + w - 266, ly, 110, 32, R.say_text("clear"), function() R.notebook_selected, R.notebook_message = {}, nil end, n == 0)
            R.panel_button("notebook:link", x + w - 146, ly, 120, 32, R.say_text("link") .. (n > 0 and (" (" .. n .. ")") or ""), link_now, n < 2)
        end
    end

    -- The documents kept, in the order found: a click opens one.
    function R.draw_documents_list(x, y, w, h)
        local ids = {}
        for _, id in ipairs(neo.documents.list()) do
            local d = DD.defs[id]
            if d and d.list ~= false then ids[#ids + 1] = id end
        end
        local top, rowH = y + 56, 54
        local per = math.max(1, math.floor((h - 56 - 96) / rowH))
        local last = math.max(1, math.ceil(#ids / per))
        R.documents_page = math.max(1, math.min(R.documents_page, last))
        local T = R.theme
        if #ids == 0 then R.text(R.say_text("no_documents"), x + 24, top, w - 48, 24, T.text_body, T.page_muted, -1, -1, false, true) end
        local icons = { letter = "letter", newspaper = "paper", file = "paper", book = "book", note = "note", photo = "photo", ticket = "ticket" }
        local mx, my = R.input.x, R.input.y
        for i = (R.documents_page - 1) * per + 1, math.min(#ids, R.documents_page * per) do
            local id = ids[i]
            local d = DD.defs[id]
            local ry = top + (i - (R.documents_page - 1) * per - 1) * rowH
            local over = mx >= x + 24 and mx < x + w - 24 and my >= ry and my < ry + rowH - 6
            R.ui.box(x + 24, ry, w - 48, rowH - 6, T.radius_control, over and T.page_tab or T.page, over and T.accent or T.page_line, T.line_thin)
            R.sketch.icon(d.icon or icons[d.kind or ""] or "paper", x + 32, ry + 4, rowH - 14, "paper")
            R.text(R.value(d.title) or id, x + 32 + rowH, ry + 4, w - 160 - rowH, 24, T.text_body, T.page_text, -1, -1, true, false)
            local n = #R.doc_pages(d)
            local sub = (d.kind and (d.kind .. ", ") or "") .. n .. " " .. string.lower(R.say_text("page")) .. (n == 1 and "" or "s")
            R.text(sub, x + 32 + rowH, ry + 26, w - 160 - rowH, 20, T.text_small, T.page_muted, -1, -1, false, false)
            R.target({ key = "document:" .. id, x = x + 24, y = ry, w = w - 48, h = rowH - 6, pointer = "zoom", label = R.value(d.title),
                act = function()
                    R.panel = nil
                    R.reading_from = "journal"
                    neo.read(id)
                end })
        end
        draw_paging("documents", x, y, w, h, R.documents_page, last, function(n) R.documents_page = n end)
    end

    local function list_in(where)
        local l = DD.settings.list
        return l == where or l == "both"
    end
    if R.journal_tabs then
        R.journal_tabs[#R.journal_tabs + 1] = { id = "notebook", label = function() return R.value(KD.settings.title) or R.say_text("notebook") end,
            shown = function() return KD.settings.notebook == true end, draw = R.draw_notebook }
        R.journal_tabs[#R.journal_tabs + 1] = { id = "documents", label = function() return R.say_text("documents") end,
            shown = function() return #DD.order > 0 and list_in("journal") end, draw = R.draw_documents_list }
    end
    R.menu_extras[#R.menu_extras + 1] = function()
        if #DD.order == 0 or not list_in("menu") then return nil end
        return { "menu:documents", R.say_text("documents"), function() R.panel, R.journal_tab = "journal", "documents" end }
    end

    -- A fact just noted, shown a moment at the top of the scene's part.
    local base_draw_countdown = R.draw_countdown
    function R.draw_countdown()
        base_draw_countdown()
        local t = R.knowledge_toast
        if not t then return end
        if not R.panel then t.left = t.left - ((R.input and R.input.ms) or 0) end
        if t.left <= 0 then R.knowledge_toast = nil return end
        local a = R.area
        local w = math.min(a.w - 40, 520)
        local th = R.measure(t.text, w - 20, R.theme.text_small)
        R.ui.notice(a.x + 16, a.y + 48, w, th + 12, t.text, "note")
    end
end
