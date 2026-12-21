-- Part of the Krolmeister Project (2019-2026).
-- ── test aids (only in a build for tests, KROL_TEST_TOOLS) ──────────────────
-- neo_test(word, ...) answers the test tool (krolneo): the state, where a target is, and a few shortcuts.
local function value_of(text)
    if text == "true" then return true end
    if text == "false" then return false end
    if text == "nil" then return nil end
    return tonumber(text) or text
end

local function sorted_pairs(t)
    local keys = {}
    for k in pairs(t or {}) do keys[#keys + 1] = tostring(k) end
    table.sort(keys)
    local out = {}
    for _, k in ipairs(keys) do out[#out + 1] = k .. "=" .. tostring(t[k] == nil and t[tonumber(k)] or t[k]) end
    return table.concat(out, ",")
end

-- "answer": the commands the open kit puzzle's preset gives as its answer (its `solve`), one a line, or "none".
R.test_words = R.test_words or {}
R.test_words.answer = function()
    local p = R.puzzle
    local preset = p and R.kit and R.kit.presets and R.kit.presets[p.kind]
    if not (preset and preset.solve) then return "none" end
    local ok, out = pcall(preset.solve, p)
    if not ok then return "error: " .. tostring(out) end
    if type(out) ~= "table" then return "none" end
    return table.concat(out, "\n")
end

-- "moves": the moves the solver would search with in the open puzzle, one a line (a move's commands joined by " | ").
R.test_words.moves = function()
    if not (R.puzzle and R.solver and R.solver.puzzle_moves) then return "none" end
    local out = {}
    for _, mv in ipairs(R.solver.puzzle_moves(R.puzzle, R.targets) or {}) do out[#out + 1] = table.concat(mv, " | ") end
    return table.concat(out, "\n")
end

-- "babble TIMBRE PITCH SPEED VARIATION FILTER TEXT...": a stock voice's babble of the text ("-" for no filter), and
-- "voice WHO FILTER TEXT...": the speaker's voice as the game holds it, custom timbre included ("=" for the speaker's
-- own filter, "-" for none); each answers the sound's digest and its length in whole milliseconds.
local function babble_answer(digest, ms) return string.format("%d %d", digest, math.floor(ms)) end
R.test_words.babble = function(timbre, pitch, speed, variation, filter, ...)
    if filter == "-" then filter = "" end
    return babble_answer(host.babble_digest(table.concat({ ... }, " "), tonumber(pitch), tonumber(speed), timbre, tonumber(variation), filter or ""))
end
R.test_words.voice = function(who, filter, ...)
    local ch = R.character(who)
    if ch.voice == false then return "off" end
    if filter == "=" then filter = ch.filter or "" elseif filter == "-" then filter = "" end
    local pitch, speed, timbre, variation, _, custom = R.voice_args(who, ch.voice)
    return babble_answer(host.babble_digest(table.concat({ ... }, " "), pitch, speed, timbre, variation, filter or "", custom))
end

function neo_test(word, a, b, ...)
    if R.test_words and R.test_words[word] then return R.test_words[word](a, b, ...) end
    if word == "solve" and R.solver then
        -- (The solver, an authoring part: "solve begin [NAME=VALUE ...]", "solve step", "solve report", "solve route".)
        return R.solver.call(a, b, ...)
    elseif word == "state" then
        local tasks = {}
        for _, t in ipairs(S.tasks) do tasks[#tasks + 1] = t.id .. (t.done and "(done)" or "") end
        local lines = {
            "scene=" .. tostring(S.scene) .. " facing=" .. tostring(S.facing) .. " stack=" .. #S.stack,
            "hand=" .. tostring(S.hand) .. " items=" .. table.concat(S.items, ","),
            "flags=" .. sorted_pairs(S.flags),
            "vars=" .. sorted_pairs(S.vars),
            "journal=" .. #S.journal .. " tasks=" .. table.concat(tasks, ","),
            "clock=" .. S.clock.day .. "/" .. neo.clock.time() .. " countdown=" .. tostring(S.countdown and S.countdown.left or "-") ..
                " hints=" .. tostring(S.hints_used or 0),
            "talk=" .. tostring(R.talk and (R.talk.id .. ":" .. tostring(R.talk.node) .. ":" .. R.talk.phase) or "-") ..
                " puzzle=" .. tostring(R.puzzle and (R.puzzle.def.id or R.puzzle.kind) or "-") ..
                " panel=" .. tostring(R.panel or "-") .. " ending=" .. tostring(R.ending and R.ending.kind or "-"),
            "caption=" .. (R.caption and R.caption.text or "-") .. " queued=" .. #R.captions,
            "difficulty=" .. tostring(neo.difficulty() or "-") .. (R.choosing and " (choosing)" or ""),
        }
        return table.concat(lines, "\n")
    elseif word == "target" and R.target_point then
        local x, y = R.target_point(a)
        return x and (x .. " " .. y) or ""
    elseif word == "target" then
        for i = #R.targets, 1, -1 do
            local t = R.targets[i]
            if t.key == a then
                if t.poly then
                    -- (A point inside the polygon: the middle of its widest row through its middle height.)
                    local top, bottom = 1e9, -1e9
                    for k = 2, #t.poly, 2 do top, bottom = math.min(top, t.poly[k]), math.max(bottom, t.poly[k]) end
                    local y = math.floor((top + bottom) / 2)
                    for x = 0, R.W do
                        if R.hits(t, x, y) then
                            local x2 = x
                            while R.hits(t, x2 + 1, y) do x2 = x2 + 1 end
                            return math.floor((x + x2) / 2) .. " " .. y
                        end
                    end
                    return ""
                end
                return math.floor(t.x + t.w / 2) .. " " .. math.floor(t.y + t.h / 2)
            end
        end
        return ""
    elseif word == "targets" then
        local keys = {}
        for _, t in ipairs(R.targets) do keys[#keys + 1] = t.key end
        return table.concat(keys, " ")
    elseif word == "flag" then
        return tostring(S.flags[a])
    elseif word == "var" and a == "kit.clashes" then
        -- (The names the kit's files registered twice, counted: a contract test expects none.)
        return tostring(#R.kit.clashes)
    elseif word == "var" then
        return tostring(S.vars[a])
    elseif word == "keep" then
        return tostring(S.keep and S.keep[a])
    elseif word == "set" then
        S.flags[a] = value_of(b)
        return "ok"
    elseif word == "go" then
        R.puzzle = nil
        neo.go(a, b)
        R.apply_pending()
        return tostring(S.scene)
    elseif word == "give" then
        neo.give(a)
        return "ok"
    elseif word == "save" then
        return neo.save(a) and "ok" or "failed"
    elseif word == "load" then
        return neo.load(a) and "ok" or "failed"
    elseif word == "busy" then
        return neo.busy() and "1" or "0"
    elseif word == "caption" then
        return R.caption and R.caption.text or ""
    elseif word == "talking" then
        return R.talk and R.talk.id or ""
    elseif word == "saying" then
        -- (A caption shown, or, in the conversation named, one to come: queued, or its next part about to begin.)
        if R.caption or R.cut then return "1" end
        return (R.talk and R.talk.id == a and (R.talk.after or #R.captions > 0)) and "1" or ""
    elseif word == "cutscene" then
        -- (The cutscene playing and its time, "-" for none; "cutscene seen ID" how often it has been seen.)
        if a == "seen" then return tostring(neo.cutscene.seen(b)) end
        local id, t = neo.cutscene.playing()
        return id and (id .. " " .. t) or "-"
    elseif word == "cutscene_state" then
        -- (What cutscene ID shows at time T, a line each: "camera X Y ZOOM", "element ID X Y W H SCALE ROTATE OPACITY
        -- FRAME", "place ID DX DY", "fade ID OPACITY"; numbers to 3 places, "-" for none.)
        local st = neo.cutscene.state(a, tonumber(b) or 0)
        if not st then return "-" end
        local function n(v) return type(v) == "number" and string.format("%.3f", v) or "-" end
        local lines = { "camera " .. n(st.camera.x) .. " " .. n(st.camera.y) .. " " .. n(st.camera.zoom) }
        for _, e in ipairs(st.elements) do
            lines[#lines + 1] = table.concat({ "element", e.id, n(e.x), n(e.y), n(e.w), n(e.h), n(e.scale), n(e.rotate), n(e.opacity), n(e.frame) }, " ")
        end
        for _, l in ipairs(st.places) do lines[#lines + 1] = "place " .. l.id .. " " .. n(l.dx) .. " " .. n(l.dy) end
        for _, f in ipairs(st.fades) do lines[#lines + 1] = "fade " .. f.id .. " " .. n(f.opacity) end
        for _, v in ipairs(st.views or {}) do lines[#lines + 1] = "view " .. v.id .. " " .. n(v.yaw) .. " " .. n(v.pitch) .. " " .. n(v.fov) end
        return table.concat(lines, "\n")
    elseif word == "where" then
        -- (Where someone is now, or at a day and "HH:MM": "scene facing", "-" for nowhere.)
        local scene, facing = neo.where(a, tonumber(b), ...)
        return scene and (scene .. (facing and (" " .. facing) or "")) or "-"
    elseif word == "advance" then
        neo.clock.advance(tonumber(a) or 0)
        return neo.clock.text()
    elseif word == "difficulty" then
        return tostring(neo.difficulty())
    elseif word == "countdown" then
        if not S.countdown then return "none" end
        return R.countdown_shown() and "shown" or "hidden"
    elseif word == "option" then
        return tostring(neo.option(a))
    elseif word == "has" then
        return neo.has(a) and "1" or "0"
    elseif word == "sketch_only" then
        host.sketch_only = a == "1" or a == "true"
        return tostring(host.sketch_only)
    elseif word == "graybox" then
        R.manifest.graybox = a == "1" or a == "true"
        return tostring(R.manifest.graybox)
    elseif word == "layer" then
        local h = neo.layer(a, b)
        return tostring(h:visible()) .. " " .. tostring(h:opacity())
    elseif word == "knows" then
        return neo.knows(a) and "1" or "0"
    elseif word == "deduced" then
        return neo.deduced(a) and "1" or "0"
    elseif word == "document" then
        return neo.documents.has(a) and "1" or "0"
    elseif word == "reading" then
        local id, page = neo.reading()
        return id and (id .. " " .. tostring(page)) or "none"
    elseif word == "learn" then
        return neo.learn(a) and "new" or "known"
    elseif word == "knowledge" then
        return R.knowledge_audit()
    elseif word == "names" then
        return R.knowledge_names()
    elseif word == "trace" then
        R.trace = a == "1" or a == "true"
        return tostring(R.trace)
    end
    return "unknown: " .. tostring(word)
end

-- ── the kit's test aids ─────────────────────────────────────────────────────
-- neo_test("kit", ...): "kit parts" (every part of the puzzle open: its states and values), "kit part ID" (the
-- states that hold for a part, "normal" for none, "none" for no such part), "kit value ID [NAME]", "kit drawn ID"
-- (where the part is drawn now, its top left with its look's offset: "X Y"), "kit seed N",
-- "kit schema" (every schema the kit knows, as JSON).
do
    local function json(v, out)
        local t = type(v)
        if t == "table" then
            local n = #v
            local count = 0
            for _ in pairs(v) do count = count + 1 end
            if n > 0 and count == n then
                out[#out + 1] = "["
                for i = 1, n do
                    if i > 1 then out[#out + 1] = "," end
                    json(v[i], out)
                end
                out[#out + 1] = "]"
            else
                local keys = {}
                for k in pairs(v) do keys[#keys + 1] = tostring(k) end
                table.sort(keys)
                out[#out + 1] = "{"
                for i, k in ipairs(keys) do
                    if i > 1 then out[#out + 1] = "," end
                    json(k, out)
                    out[#out + 1] = ":"
                    local x = v[k]
                    if x == nil then x = v[tonumber(k)] end
                    json(x, out)
                end
                out[#out + 1] = "}"
            end
        elseif t == "string" then
            out[#out + 1] = '"' .. v:gsub('[%c"\\]', function(c)
                if c == '"' then return '\\"' elseif c == "\\" then return "\\\\" elseif c == "\n" then return "\\n" end
                return string.format("\\u%04x", c:byte())
            end) .. '"'
        elseif t == "number" or t == "boolean" then
            out[#out + 1] = tostring(v)
        elseif t == "function" then
            out[#out + 1] = '"function"'
        else
            out[#out + 1] = "null"
        end
    end

    local function states_of(p, part)
        local _, on = R.part_look(p, part)
        local out = {}
        for _, name in ipairs(R.part_states) do
            if on[name] then out[#out + 1] = name end
        end
        return #out > 0 and table.concat(out, " ") or "normal"
    end

    local function values_of(p, id)
        local ps = p.state.parts[id]
        local out = {}
        for k, v in pairs(ps and ps.values or {}) do out[#out + 1] = tostring(k) .. "=" .. tostring(v) end
        table.sort(out)
        return table.concat(out, " ")
    end

    local base = neo_test
    function neo_test(word, ...)
        local a, b, c = ...
        if word ~= "kit" then return base(word, ...) end
        local p = R.puzzle
        if a == "seed" then
            R.kit.seed(tonumber(b) or 1)
            return "ok"
        elseif a == "schema" then
            local out = {}
            json(R.kit.schemas(), out)
            return table.concat(out)
        end
        if not p then return "no puzzle" end
        if a == "parts" then
            local ids = {}
            for id in pairs(p.by_id or {}) do ids[#ids + 1] = id end
            table.sort(ids)
            local lines = {}
            for _, id in ipairs(ids) do
                local vals = values_of(p, id)
                lines[#lines + 1] = id .. " [" .. states_of(p, p.by_id[id]) .. "]" .. (vals ~= "" and (" " .. vals) or "")
            end
            return table.concat(lines, "\n")
        elseif a == "part" then
            local part = p.by_id and p.by_id[b]
            if not part then return "none" end
            return states_of(p, part)
        elseif a == "value" then
            return tostring(R.kit.get(p, b, c))
        elseif a == "drawn" then
            local part = p.by_id and p.by_id[b]
            if not part then return "none" end
            local look = R.part_look(p, part)
            local o = type(look.offset) == "table" and look.offset or {}
            return math.floor(part.x + (o[1] or o.x or 0) + 0.5) .. " " .. math.floor(part.y + (o[2] or o.y or 0) + 0.5)
        end
        return "unknown: kit " .. tostring(a)
    end
end

-- ── knowledge and documents' test aids ──────────────────────────────────────
-- R.knowledge_audit(): every deduction made by linking its facts (from a fresh copy of the state each time), a wrong
-- link refused, every fact a spot or deduction names defined, and every page of every document opened with its
-- spots there to click; the state is put back after. "ok N" or "FAIL: ..." (one a line).
-- R.knowledge_names(): what the game defines that a clue board may name, one a line ("fact ID", "document ID",
-- "deduction ID", "scene ID", "place SCENE/ID", "conversation ID", "reply CONV/NODE/N", "item ID").
do
    local KD, DD = R.knowledge, R.documents
    function R.knowledge_audit()
        local saved = R.serialize(S)
        local keep = { reading = R.reading, panel = R.panel, captions = R.captions, caption = R.caption, pending = R.pending, toast = R.knowledge_toast }
        local fails, n = {}, 0
        local function fresh() S = R.unserialize(saved) R.reading = nil end
        local function fail(text) fails[#fails + 1] = "FAIL: " .. text end
        for _, id in ipairs(KD.deduction_order) do
            local d = KD.deductions[id]
            fresh()
            -- (Audited as not yet made, whatever the state now.)
            local st = R.knowledge_state()
            st.deduced[id] = nil
            if d.learn then st.known[d.learn] = nil end
            for _, f in ipairs(d.from) do
                if not KD.facts[f] then fail("deduction " .. id .. " links the undefined fact " .. f) end
                neo.learn(f, "test")
            end
            if d.learn and not KD.facts[d.learn] then fail("deduction " .. id .. " concludes the undefined fact " .. d.learn) end
            if not d.auto and (not d.when or R.value(d.when, d)) then
                local ok = neo.link(d.from)
                if not ok then fail("deduction " .. id .. " is not made by linking " .. table.concat(d.from, "+")) end
                if d.learn and not neo.knows(d.learn) then fail("deduction " .. id .. " did not teach " .. d.learn) end
            elseif d.auto and not neo.deduced(id) and (not d.when or R.value(d.when, d)) then
                fail("deduction " .. id .. " (made by itself) was not made once its facts were known")
            end
            -- (A link of one of its facts with a fact of none of its own is refused.)
            local other
            for _, fid in ipairs(KD.fact_order) do
                local inside = false
                for _, f in ipairs(d.from) do if f == fid then inside = true end end
                for _, did in ipairs(KD.deduction_order) do
                    local e = KD.deductions[did]
                    if #e.from == 2 and ((e.from[1] == d.from[1] and e.from[2] == fid) or (e.from[2] == d.from[1] and e.from[1] == fid)) then inside = true end
                end
                if not inside and not other then other = fid end
            end
            if other then
                fresh()
                neo.learn({ d.from[1], other }, "test")
                if neo.link({ d.from[1], other }) then fail("the wrong link " .. d.from[1] .. "+" .. other .. " made a deduction") end
            end
            n = n + 1
        end
        for _, id in ipairs(DD.order) do
            local def = DD.defs[id]
            fresh()
            if not neo.read(id) then fail("document " .. id .. " does not open") end
            for at = 1, #R.doc_pages(def) do
                if at > 1 then neo.turn_page(1) end
                local entry = R.doc_pages(def)[at]
                R.targets = {}
                R.draw_reader()
                local keys = {}
                for _, t in ipairs(R.targets) do keys[t.key] = true end
                for _, spot in ipairs(R.page_spots(entry.page)) do
                    for _, f in ipairs(R.knowledge_list(spot.learn)) do if not KD.facts[f] then fail("document " .. id .. ", spot " .. tostring(spot.id) .. " teaches the undefined fact " .. f) end end
                    if (not spot.when or R.value(spot.when, spot)) and not keys["doc:spot:" .. tostring(spot.id)] then
                        fail("document " .. id .. ", page " .. at .. ": the spot " .. tostring(spot.id) .. " cannot be clicked")
                    end
                end
                if not keys["doc:close"] then fail("document " .. id .. ", page " .. at .. ": no way to close it") end
                n = n + 1
            end
            R.reading = nil
        end
        S = R.unserialize(saved)
        R.reading, R.panel, R.captions, R.caption, R.pending, R.knowledge_toast = keep.reading, keep.panel, keep.captions, keep.caption, keep.pending, keep.toast
        R.targets = {}
        if #fails > 0 then return table.concat(fails, "\n") end
        return "ok " .. n
    end

    function R.knowledge_names()
        local out = {}
        local function add(kind, id) out[#out + 1] = kind .. " " .. id end
        for _, id in ipairs(KD.fact_order) do add("fact", id) end
        for _, id in ipairs(KD.deduction_order) do add("deduction", id) end
        for _, id in ipairs(DD.order) do add("document", id) end
        local function sorted(t)
            local ks = {}
            for k in pairs(t) do ks[#ks + 1] = k end
            table.sort(ks)
            return ks
        end
        for _, sid in ipairs(sorted(R.D.scenes)) do
            local sc = R.D.scenes[sid]
            add("scene", sid)
            local lists = { sc.places }
            for _, f in ipairs(type(sc.facings) == "table" and sc.facings or {}) do lists[#lists + 1] = f.places end
            for _, L in ipairs(sc.layers or {}) do lists[#lists + 1] = L.places end
            for _, list in ipairs(lists) do
                for _, p in ipairs(type(list) == "table" and list or {}) do if p.id then add("place", sid .. "/" .. p.id) end end
            end
        end
        for _, cid in ipairs(sorted(R.D.conversations)) do
            add("conversation", cid)
            local c = R.D.conversations[cid]
            for _, nid in ipairs(sorted(type(c.nodes) == "table" and c.nodes or {})) do
                for i in ipairs(type(c.nodes[nid].replies) == "table" and c.nodes[nid].replies or {}) do add("reply", cid .. "/" .. nid .. "/" .. i) end
            end
        end
        for _, iid in ipairs(sorted(R.D.items)) do add("item", iid) end
        return table.concat(out, "\n")
    end
end

-- ── languages (53_languages_and_voices.lua) ─────────────────────────────────
-- "language": the language now; "language shown": every text drawn since the start, in the order first drawn;
-- "language untranslated": those drawn as they were, the language's table having no entry for them; "language
-- glyphs ID": how many characters of ID's table and words no typeface can draw; "language texts": the interface's
-- words as JSON; "language lines": the lines the game gave ids (neo.lines) as JSON.
if R.lang then
    local LG = R.lang
    local shown, shown_order, kept, kept_order = {}, {}, {}, {}
    local outputs_of, outputs = nil, {}
    local base_shown = R.shown_text
    function R.shown_text(s)
        local out = base_shown(s)
        if not shown[out] then
            shown[out] = true
            shown_order[#shown_order + 1] = out
        end
        if LG.data and out == s and not kept[s] then
            local _, _, entry = R.translate(s)
            -- (A text that is itself one of the table's translations, as the interface's words are when drawn.)
            if outputs_of ~= LG.data then
                outputs_of, outputs = LG.data, {}
                for _, e in pairs(LG.data.lines or {}) do
                    local t = type(e) == "table" and e.text or e
                    if type(t) == "string" then
                        outputs[t] = true
                        for piece in (t .. "|"):gmatch("%s*(.-)%s*|") do outputs[piece] = true end
                    end
                end
                for _, t in pairs(LG.data.texts or {}) do if type(t) == "string" then outputs[t] = true end end
            end
            -- (Nor one made of translations: by neo.text, or an option's translated name and its value.)
            local made = LG.made[s] ~= nil or outputs[s:match("^(.-): ") or ""]
            if entry == nil and not outputs[s] and not made then
                kept[s] = true
                kept_order[#kept_order + 1] = s
            end
        end
        return out
    end
    local function quoted(s)
        return '"' .. tostring(s):gsub('[%c"\\]', function(c)
            if c == "\n" then return "\\n" end
            if c == '"' or c == "\\" then return "\\" .. c end
            return string.format("\\u%04x", c:byte())
        end) .. '"'
    end
    local function json_text(t)
        local keys = {}
        for k in pairs(t) do keys[#keys + 1] = tostring(k) end
        table.sort(keys)
        local parts = {}
        for _, k in ipairs(keys) do parts[#parts + 1] = quoted(k) .. ":" .. quoted(t[k]) end
        return "{" .. table.concat(parts, ",") .. "}"
    end
    local base = neo_test
    function neo_test(word, a, b, ...)
        if word ~= "language" then return base(word, a, b, ...) end
        if a == nil then return tostring(LG.now) end
        if a == "shown" then return table.concat(shown_order, "\n") end
        if a == "untranslated" then return table.concat(kept_order, "\n") end
        if a == "texts" then return json_text(R.default_texts) end
        if a == "lines" then return json_text(LG.source_lines) end
        if a == "glyphs" then
            local data = R.language_data(b or LG.now)
            if not data then return "0" end
            local n = 0
            local function count(t)
                if type(t) == "string" then n = n + host.text_missing(t, R.theme.font) end
                if type(t) == "table" and type(t.text) == "string" then n = n + host.text_missing(t.text, R.theme.font) end
            end
            for _, e in pairs(data.lines or {}) do count(e) end
            for _, e in pairs(data.texts or {}) do count(e) end
            return tostring(n)
        end
        local rest = table.concat({ b, ... }, " ")
        if a == "caption" then
            local c = R.caption
            if not c then return "none" end
            if b == "recorded" then return c.recorded and "yes" or "no" end
            if b == "part" then return tostring(c.part or 1) end
            if b == "line" then return tostring(c.line) end
            return c.text
        end
        if a == "music" then return tostring(LG.duck_set or "-") end
        if a == "drawn" then return shown[rest] and "yes" or "no" end
        if a == "picture" then
            local w, h = host.picture_size(b)
            return w and (w .. " " .. h) or "none"
        end
        if a == "filtered" then
            -- (Whether the recording b heard through the filter differs from it as it is; "-" for none.)
            local filter = select(1, ...) or ""
            if filter == "-" then filter = "" end
            local plain, heard = host.voice_digest(b, ""), host.voice_digest(b, filter)
            if not plain then return "none" end
            return plain ~= heard and "yes" or "no"
        end
        if a == "id" then return R.line_id(rest) end
        if a == "font" then return tostring(R.theme.font) end
        if a == "first_start" then
            -- (A first start as a client with the system's language b makes it: no choice kept.)
            R.options.language = nil
            R.panel, R.ending = nil, nil
            LG.ask = #LG.list > 1 and LG.settings.ask ~= false
            LG.initial = R.language_for(b) or (LG.by_id[LG.settings.default or ""] and LG.settings.default) or LG.source
            R.options_cache = nil
            R.use_language(LG.initial)
            R.new_game()
            return R.choosing_language and ("choosing " .. LG.now) or ("playing " .. LG.now)
        end
        return "no such language word: " .. tostring(a)
    end
end
