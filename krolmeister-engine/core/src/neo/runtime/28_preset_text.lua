-- Part of the Krolmeister Project (2019-2026).
-- ── presets: quiz and text ───────────────────────────────────────────────────
-- typed: fields with accepted answers (a case rule, an answer within the text, length, characters, typeface), a
-- search that lists the rows of a declared table matching what is typed, an on-screen keyboard of any letters.
-- quiz: questions answered by a choice, by typing, by picking every choice that fits, by judging a given answer
-- (stamped right or wrong) or by browsing items and picking one; several questions to a page submitted at once,
-- rounds with their own pass marks, questions drawn and shuffled, retries.
-- chat: a typed conversation answered by keywords, with a transcript, misses and endings.
-- scored_talk: a conversation (one of the game's, or given in place) whose replies carry points, judged against a
-- pass mark at its end; or a deduction board, cards linked to make an accusation.
-- Goal kinds added for every kit puzzle: text, compare, links. Look kinds: text_block, transcript.
do
local K = R.kit

K.add_event("submit")

-- The scene's points the presets lay their parts out in (a layout moves any part).
local W = 800

local function list_of(v)
    if v == nil then return {} end
    if type(v) == "table" then return v end
    return { v }
end

local function copy(t)
    local out = {}
    for k, v in pairs(t or {}) do out[k] = v end
    return out
end

local function joined(a, b)
    local out = {}
    for _, x in ipairs(a or {}) do out[#out + 1] = x end
    for _, x in ipairs(b or {}) do out[#out + 1] = x end
    return out
end

-- ── text matched against accepted answers ───────────────────────────────────
-- `case` (ignore; exact), `spaces` (trim: runs of spaces as one, none at the ends; ignore: none counted; exact),
-- `punctuation` (keep; ignore), `match` (whole: the whole text; within: the answer anywhere in it; word: the answer
-- as a word or words of it).
local function norm(s, o)
    s = tostring(s == nil and "" or s)
    if o.case ~= "exact" then s = s:lower() end
    if o.punctuation == "ignore" then s = (s:gsub("%p", "")) end
    if o.spaces == "ignore" then
        s = (s:gsub("%s+", ""))
    elseif o.spaces ~= "exact" then
        s = (s:gsub("%s+", " "):gsub("^ ", ""):gsub(" $", ""))
    end
    return s
end

local function as_words(s) return " " .. (s:gsub("%p", " "):gsub("%s+", " ")) .. " " end

local function fits(given, want, o)
    local g = norm(given, o)
    for _, a in ipairs(list_of(want)) do
        local w = norm(a, o)
        if o.match == "within" then
            if w ~= "" and g:find(w, 1, true) then return true end
        elseif o.match == "word" then
            local ww = as_words(w)
            if ww ~= "  " and ww ~= " " and as_words(g):find(ww, 1, true) then return true end
        elseif g == w then
            return true
        end
    end
    return false
end
K.text_fits = fits

local TEXT_RULES = {
    { id = "match", type = "choice", default = "whole", choices = { "whole", "within", "word" }, group = "judging",
        label = "An answer is the whole text, within it, or words of it",
        help = "whole: the text typed must be the answer; within: the answer anywhere in it; word: the answer's words among its words." },
    { id = "case", type = "choice", default = "ignore", choices = { "ignore", "exact" }, group = "judging", label = "Capitals",
        help = "ignore: capitals and small letters count the same; exact: they must match." },
    { id = "spaces", type = "choice", default = "trim", choices = { "trim", "ignore", "exact" }, group = "judging", label = "Spaces",
        help = "trim: spaces at the ends are left out; ignore: every space is left out; exact: spaces must match." },
    { id = "punctuation", type = "choice", default = "keep", choices = { "keep", "ignore" }, group = "judging", label = "Punctuation",
        help = "keep: punctuation must match; ignore: it is left out before judging." },
}

local function rules_of(o)
    return { match = o.match, case = o.case, spaces = o.spaces, punctuation = o.punctuation }
end

local function with(list, more)
    local out = {}
    for _, x in ipairs(list) do out[#out + 1] = copy(x) end
    for _, x in ipairs(more or {}) do out[#out + 1] = x end
    return out
end

-- Help lines for the editor, by option id: the preset's own, then these shared ones.
local COMMON_HELP = {
    match = "whole: the text must be the answer; within: the answer may be anywhere in it; word: the answer must be a word or words of it",
    case = "ignore: capitals don't matter; exact: they must match",
    spaces = "trim: runs of spaces count as one and none at the ends; ignore: spaces never count; exact: they must match",
    punctuation = "keep: punctuation must match; ignore: it is left out before comparing",
    length = "The most characters a field takes (0: any number)",
    mask = "Which characters a field takes: any, digits, letters, alnum, or a character class such as [0-9A-F]",
    input_case = "Letters as typed, or turned to capitals or to small letters",
    keyboard = "physical: the player's keyboard; onscreen: keys drawn under the field",
    keys = "The characters of the on-screen keys, in order",
    per_row = "On-screen keys in each row",
    key_size = "Each on-screen key's size, in points",
    font = "The typeface of the puzzle's texts",
    text_size = "The size of the puzzle's texts",
    field_color = "The color of a field's box (none: the theme's field)",
    tries = "Wrong tries before the puzzle is lost (0: never lost)",
    on_lose = "What happens on losing: an outcome such as { leave = true, flag = \"x\" }; nothing given resets the puzzle",
    misses = "Messages that nothing fits before the chat is lost (0: never lost)",
    submit_label = "The label of the Submit part (else the game's word for Enter)",
    score_label = "The word before the score",
    show_score = "The score is shown at the top right",
}

local function helped(schema, help)
    for _, o in ipairs(schema) do
        o.help = o.help or (help and help[o.id]) or COMMON_HELP[o.id]
        if not o.help then R.log("kit: option " .. o.id .. " has no help line") end
    end
    return schema
end

-- ── goal kinds ──────────────────────────────────────────────────────────────
-- text: each part's text (value `name`) fits one of its accepted answers, by the text rules above.
K.register("goal", "text", {
    schema = with({
        { id = "parts", type = "list", group = "goal", label = "Accepted answers by part ({ [ID] = text or list })", help = "Each part and the answers it accepts: { [ID] = text, or a list of texts }." },
        { id = "name", type = "text", default = "value", group = "goal", label = "Value name", help = "The value of each part read as its text." },
    }, TEXT_RULES),
    check = function(p, spec)
        local n, total = 0, 0
        for id, want in pairs(type(spec.parts) == "table" and spec.parts or {}) do
            total = total + 1
            if fits(K.get(p, id, spec.name), want, spec) then n = n + 1 end
        end
        return total > 0 and n == total, total > 0 and n / total or 0
    end,
    ready = function(p, spec)
        for id in pairs(type(spec.parts) == "table" and spec.parts or {}) do
            local v = K.get(p, id, spec.name)
            if v == nil or v == "" then return false end
        end
        return true
    end,
})

-- compare: a part's value against numbers (or equal to a value).
K.register("goal", "compare", {
    schema = {
        { id = "part", type = "part", group = "goal", label = "Part", help = "The part whose value is compared." },
        { id = "name", type = "text", default = "value", group = "goal", label = "Value name", help = "The value of the part that is read." },
        { id = "equals", type = "answer", group = "goal", label = "Equals", help = "The value must be this." },
        { id = "at_least", type = "number", group = "goal", label = "At least", help = "The value must be at least this." },
        { id = "at_most", type = "number", group = "goal", label = "At most", help = "The value must be at most this." },
        { id = "above", type = "number", group = "goal", label = "Above", help = "The value must be more than this." },
        { id = "below", type = "number", group = "goal", label = "Below", help = "The value must be less than this." },
    },
    check = function(p, spec)
        local v = K.get(p, spec.part or "", spec.name)
        if spec.equals ~= nil then return v ~= nil and tostring(v) == tostring(spec.equals) end
        local n = tonumber(v) or 0
        local ok = (spec.at_least == nil or n >= spec.at_least) and (spec.at_most == nil or n <= spec.at_most)
            and (spec.above == nil or n > spec.above) and (spec.below == nil or n < spec.below)
        local share = ok and 1 or ((spec.at_least and spec.at_least > 0) and math.max(0, math.min(1, n / spec.at_least)) or 0)
        return ok, share
    end,
})

-- links: the connect take's links join these pairs (either way round); `only`: and no others.
K.register("goal", "links", {
    schema = {
        { id = "pairs", type = "list", group = "goal", label = "Pairs of parts joined ({ { A, B }, ... })", help = "The pairs of parts that must be joined: { { A, B }, ... }." },
        { id = "only", type = "bool", default = false, group = "goal", label = "No other links", help = "On: no links other than these may be drawn." },
    },
    check = function(p, spec)
        local drawn = K.links_drawn and K.links_drawn(p) or {}
        local have = {}
        for _, l in ipairs(drawn) do
            have[l.a .. "|" .. l.b] = true
            have[l.b .. "|" .. l.a] = true
        end
        local n, total = 0, 0
        for _, pr in ipairs(type(spec.pairs) == "table" and spec.pairs or {}) do
            total = total + 1
            if have[tostring(pr[1]) .. "|" .. tostring(pr[2])] then n = n + 1 end
        end
        local ok = total > 0 and n == total and (not spec.only or #drawn == total)
        return ok, total > 0 and n / total or 0
    end,
})

-- ── looks ───────────────────────────────────────────────────────────────────
local FONTS = { "arial", "arial-bold", "arial-italic", "arial-bolditalic", "courier", "courier-bold", "courier-italic" }

-- text_block: the part's label wrapped in its box, in the part's `font`, `align` (left, center, right) and `valign`
-- (top, middle); filled with its color; framed when it takes clicks (`button`) or is selected; a field with `caret`
-- shows one while it has the typing. With no color of its own, a button is the theme's control face (R.kit.face), a
-- field the theme's field (`surface`, `control_line`, `accent` while it has the typing), and other text sits on the
-- backdrop in `scene_text`.
K.register("look", "text_block", {
    draw = function(p, part, look, on, x, y, w, h)
        local T = R.theme
        local sx, sy = R.area.x + x, R.area.y + y
        local ink = T.scene_text
        if part.button and look.color == nil then
            local face, edge, fink, width = K.face(look, { hover = on.hover, pressed = on.pressed, disabled = on.disabled,
                correct = on.correct, selected = on.selected })
            R.ui.box(sx, sy, w, h, T.radius_control, face, edge, width)
            ink = fink
        elseif part.caret and look.color == nil then
            R.ui.box(sx, sy, w, h, T.radius_control, T.surface, on.selected and T.accent or T.control_line,
                on.selected and T.focus_width or T.line_thin)
            ink = T.text
        else
            if look.color then R.fill(sx, sy, w, h, on.hover and part.button and R.shade(look.color, 1.3) or look.color) end
            if on.selected then
                R.frame(sx, sy, w, h, T.line_thick, T.mark)
            elseif part.button or part.caret then
                R.frame(sx, sy, w, h, T.line_thin, T.control_line)
            end
        end
        local s = look.label
        if s == nil or s == false then s = "" end
        s = tostring(s)
        if part.caret and on.selected then s = s .. "_" end
        if s == "" then return end
        local c = R.color(look.text_color or ink)
        local ax = part.align == "center" and 0 or (part.align == "right" and 1 or -1)
        local ay = part.valign == "top" and -1 or 0
        host.text(s, sx + 8, sy + 4, w - 16, h - 8, look.size or T.text_body, c[1], c[2], c[3], c[4], ax, ay, part.font or T.font,
            true, false)
    end,
})

-- transcript: the lines of a chat, the newest at the bottom, each "Name: text" in its speaker's color.
K.register("look", "transcript", {
    draw = function(p, part, look, on, x, y, w, h)
        local st = p.kit and p.kit.text
        local lines = st and st.lines or {}
        local sx, sy = R.area.x + x, R.area.y + y
        if look.color then R.fill(sx, sy, w, h, look.color) end
        R.frame(sx, sy, w, h, R.theme.line_thin, R.theme.control_line)
        local size, pad, font = look.size or R.theme.text_body, 8, part.font or R.theme.font
        local function line_text(l) return (l.name and l.name ~= "" and (l.name .. ": ") or "") .. l.text end
        local hs, used, first = {}, 0, #lines + 1
        for i = #lines, 1, -1 do
            local hh = host.text(line_text(lines[i]), 0, 0, w - 2 * pad, 10000, size, 255, 255, 255, 255, -1, -1, font, true, true) or size
            if used + hh > h - 2 * pad then break end
            used = used + hh + 4
            hs[i], first = hh, i
        end
        local yy = sy + pad
        for i = first, #lines do
            local l = lines[i]
            local c = R.color(l.who == "you" and (part.you_color or "sky") or (l.who == "note" and "gray" or (part.other_color or "cream")))
            host.text(line_text(l), sx + pad, yy, w - 2 * pad, hs[i] + 2, size, c[1], c[2], c[3], c[4], -1, -1, font, true, false)
            yy = yy + hs[i] + 4
        end
    end,
})

-- ── the presets' own state and dressing ─────────────────────────────────────
-- p.kit.text: the open preset's state; its `dress(p, by_id)` labels the parts each frame and sets `hidden` on those
-- not there now, which are then left out before any take attaches to them.
K.base_hook("text", {
    parts = function(p, m, out)
        local st = p.kit.text
        if not (st and st.dress) then return end
        local by = {}
        for _, part in ipairs(out) do by[part.id] = part end
        st.dress(p, by)
        local n = 0
        for i = 1, #out do
            local part = out[i]
            out[i] = nil
            if not part.hidden then
                n = n + 1
                out[n] = part
            end
        end
    end,
})

local function options_of(name, p) return K.with_defaults(K.presets[name].schema, p.def) end

-- A judging asked for: raised as `submit` at the end of the frame, so that the rules judge it (check = "on:submit").
local function submit_due(p) p.kit.text.due = true end

local function raise_due(p)
    local st = p.kit.text
    if st and st.due then
        st.due = false
        K.emit(p, "submit", nil, {})
    end
end

local function lose_of(o)
    if (o.tries or 0) <= 0 and (o.misses or 0) <= 0 then return nil end
    return { tries = (o.tries or 0) > 0 and o.tries or nil, errors = (o.misses or 0) > 0 and o.misses or nil, outcome = o.on_lose }
end

local KEEP_COUNTS = { "parts", "values", "hand" }

local function field_part(id, x, y, w, h, o, extra)
    local t = { id = id, x = x, y = y, w = w, h = h, look_kind = "text_block", color = o.field_color, caret = true,
        show = "value", value = "", font = o.font, size = o.text_size, align = "left" }
    for k, v in pairs(extra or {}) do t[k] = v end
    return t
end

local function type_take(o, f)
    f = f or {}
    return { take = "type", length = f.length or o.length, mask = f.mask or o.mask, case = f.input_case or o.input_case,
        keyboard = o.keyboard, keys = o.keys, per_row = o.per_row, key_size = o.key_size, enter = "key" }
end

local KEYBOARD = {
    { id = "length", type = "int", default = 0, min = 0, by_level = true, group = "field", label = "Length (0: any)" },
    { id = "mask", type = "text", default = "any", group = "field", label = "Characters (any, digits, letters, alnum, or a class)" },
    { id = "input_case", type = "choice", default = "keep", choices = { "keep", "upper", "lower" }, group = "field", label = "Typed as" },
    { id = "keyboard", type = "choice", default = "physical", choices = { "physical", "onscreen" }, group = "keyboard", label = "Keyboard" },
    { id = "keys", type = "text", default = "ABCDEFGHIJKLMNOPQRSTUVWXYZ", group = "keyboard", label = "On-screen keys" },
    { id = "per_row", type = "int", default = 10, min = 1, group = "keyboard", label = "Keys to a row" },
    { id = "key_size", type = "int", default = 36, min = 8, group = "keyboard", label = "Key size" },
    { id = "font", type = "choice", default = "arial", choices = FONTS, group = "look", label = "Typeface" },
    { id = "text_size", type = "int", default = 18, min = 6, group = "look", label = "Text size" },
    { id = "field_color", type = "text", group = "look", label = "Field color" },
}

local LOSING = {
    { id = "tries", type = "int", default = 0, min = 0, by_level = true, group = "losing", label = "Lost after wrong tries (0: never)" },
    { id = "on_lose", type = "function", form = "list", group = "losing", label = "Outcome on losing (else it resets)" },
}

-- ── typed ───────────────────────────────────────────────────────────────────
-- Fields `field:N` (or their own ids) with captions `caption:N`; judged as Enter is pressed in one (submit = enter),
-- on the Submit part `submit` (button), or as the text changes (auto). With `search`, a field `query` lists the rows
-- whose text (and `keys`) hold what is typed as parts `result:1` to `result:N`; clicking one chooses its row (the
-- value `chosen` of `query`), and the answer is the row's id.
local function search_rows(o, text)
    local out = {}
    local q = norm(text, { case = "ignore" })
    if #q < (o.min_chars or 1) then return out end
    for _, row in ipairs(type(o.search) == "table" and o.search or {}) do
        local hay = norm(tostring(row.text or "") .. " " .. tostring(row.keys or ""), { case = "ignore" })
        local hit
        if o.search_by == "start" then
            hit = as_words(hay):find(" " .. q, 1, true) ~= nil
        else
            hit = hay:find(q, 1, true) ~= nil
        end
        if hit then out[#out + 1] = row end
        if #out >= (o.results or 5) then break end
    end
    return out
end

-- The answer, for the solver: each field with an answer of its own (or the puzzle's) emptied and its first accepted
-- text typed, then sent as the puzzle judges (Enter, the Submit part, or as it fits); with a search, the wanted
-- row's text typed and the row it lists chosen.
local function first_text(a)
    if type(a) == "table" then a = a[1] end
    if a == nil then return nil end
    return tostring(a)
end
-- (On a keyboard drawn on the screen, each character's key clicked; a character it lacks: false.)
local function clear_and_type(p, id, text, out, o)
    out[#out + 1] = "click puzzle:" .. id
    local screen = o and o.keyboard == "onscreen"
    for _ = 1, #tostring(K.get(p, id) or "") do out[#out + 1] = screen and "click puzzle:typekey:back" or "key 8" end
    if not screen then
        out[#out + 1] = "type " .. text
        return true
    end
    local keys = tostring(o.keys or "")
    for ch in tostring(text):gmatch(".") do
        local at = keys:find(ch, 1, true) or keys:find(ch:upper(), 1, true) or keys:find(ch:lower(), 1, true)
        if not at then return false end
        out[#out + 1] = "click puzzle:typekey:" .. at
    end
    return true
end
local function typed_answer(p)
    local o = options_of("typed", p)
    local out = {}
    if type(o.search) == "table" then
        local want = first_text(o.answer)
        for _, row in ipairs(o.search) do
            if tostring(row.id) == want then
                local text = tostring(row.text or row.id)
                if not clear_and_type(p, "query", text, out, o) then return nil end
                for k, r in ipairs(search_rows(o, text)) do
                    if r == row then
                        out[#out + 1] = "wait 100"
                        out[#out + 1] = "click puzzle:result:" .. k
                        out[#out + 1] = "wait 200"
                        return out
                    end
                end
                return nil
            end
        end
        return nil
    end
    local fields = type(o.fields) == "table" and #o.fields > 0 and o.fields or { { answer = o.answer } }
    for i, f in ipairs(fields) do
        local a = f.answer
        if a == nil and i == 1 then a = o.answer end
        local text = first_text(a)
        if text and not clear_and_type(p, f.id or ("field:" .. i), text, out, o) then return nil end
    end
    if #out == 0 then return nil end
    if o.submit == "button" then out[#out + 1] = "click puzzle:submit"
    elseif o.submit ~= "auto" then out[#out + 1] = o.keyboard == "onscreen" and "click puzzle:typekey:enter" or "key 13" end
    out[#out + 1] = "wait 200"
    return out
end

K.preset("typed", {
    solve = function(p) return typed_answer(p) end,
    about = "A field (or several) the player types an answer into, or a search box that lists rows of a table to choose from.",
    player = "Types a word, a name or a number and presses Enter (or Submit); or types into the search and clicks a row.",
    examples = { "a password", "a name on a form", "a code typed on a terminal", "a library catalog search",
        "a word spelled on drawn letter keys" },
    start = { title = "Password", answer = { "lighthouse", "light house" } },
    schema = helped(with(with({
        { id = "answer", type = "answer", by_level = true, group = "answer", label = "Accepted answer (a text or a list)" },
        { id = "fields", type = "list", group = "fields", label = "Fields",
            items = {
                { id = "id", type = "text", label = "Id (field:N)", help = "The field's part id (none: field:1, field:2... in order)." },
                { id = "answer", type = "answer", label = "Accepted answer", help = "The answer this field accepts (a text or a list), by the puzzle's text rules." },
                { id = "label", type = "text", label = "Caption", help = "A caption shown with the field (the part caption:N)." },
                { id = "x", type = "int", help = "The field's left edge, in the puzzle's points." },
                { id = "y", type = "int", help = "The field's top edge, in the puzzle's points." },
                { id = "w", type = "int", help = "The field's width, in points." },
                { id = "h", type = "int", help = "The field's height, in points." },
                { id = "length", type = "int", min = 0, help = "The most characters this field takes (0: any number; none: the puzzle's)." },
                { id = "mask", type = "text", help = "Which characters this field takes: any, digits, letters, alnum or a character class (none: the puzzle's)." },
                { id = "input_case", type = "choice", choices = { "keep", "upper", "lower" }, help = "Letters as typed, or turned to capitals or small letters, in this field (none: the puzzle's)." },
            } },
        { id = "submit", type = "choice", default = "enter", choices = { "enter", "button", "auto" }, group = "answer", label = "Judged on" },
        { id = "submit_label", type = "text", group = "answer", label = "Submit part's label" },
        { id = "clear_on_wrong", type = "bool", default = true, group = "answer", label = "Fields cleared on a wrong try" },
        { id = "answers", type = "list", group = "answer", label = "More answers ({ id, answer, field, outcome })",
            items = {
                { id = "id", type = "text", help = "The answer's name: once given, the flag answer.PUZZLE.ID is set." },
                { id = "answer", type = "answer", help = "The text (or list of texts) that gives this answer." },
                { id = "field", type = "part", help = "The field it is typed into (none: the first field)." },
                { id = "outcome", type = "function", form = "list", help = "What happens when it is given (an outcome: steps, a flag, solve, lose...)." },
            } },
        { id = "search", type = "list", group = "search", label = "Search rows ({ id, text, keys })",
            items = { { id = "id", type = "text", help = "The row's id: the answer when the row is chosen (the value chosen of query)." },
                { id = "text", type = "text", help = "The row's text, shown in the results and searched." },
                { id = "keys", type = "text", help = "More words the search finds the row by, not shown." } } },
        { id = "results", type = "int", default = 5, min = 1, group = "search", label = "Rows listed" },
        { id = "min_chars", type = "int", default = 1, min = 0, group = "search", label = "Characters before rows are listed" },
        { id = "search_by", type = "choice", default = "within", choices = { "within", "start" }, group = "search",
            label = "A row matches with the text within it, or at a word's start" },
    }, TEXT_RULES), with(KEYBOARD, LOSING)), {
        answer = "The text that solves, or a list of texts any of which solves (with search: the id of the row to choose)",
        fields = "Fields to type into, each with its own answer, caption, place, length and characters; none: one field",
        submit = "enter: judged as Enter is pressed; button: judged on the Submit part; auto: solved as soon as the text fits",
        clear_on_wrong = "A wrong try empties the fields",
        answers = "Further answers, each with its own outcome (a flag, a line said...) instead of solving",
        search = "Rows of a table to search: each { id, text, keys } (keys: further words it is found by)",
        results = "How many matching rows are listed at once",
        min_chars = "How many characters must be typed before rows are listed",
        search_by = "within: a row matches when what is typed is anywhere in it; start: at the start of one of its words",
    }),
    expand = function(o)
        local m = { parts = {}, takes = {}, reset = KEEP_COUNTS, lose = lose_of(o) }
        local rules = rules_of(o)
        local fields = type(o.fields) == "table" and #o.fields > 0 and o.fields or { { answer = o.answer } }
        local want, first = {}, nil
        if type(o.search) == "table" then
            m.parts[1] = field_part("query", 200, 100, 400, 40, o)
            m.takes[1] = type_take(o)
            m.takes[1].parts = "query"
            for i = 1, o.results do
                m.parts[#m.parts + 1] = { id = "result:" .. i, x = 200, y = 150 + (i - 1) * 42, w = 400, h = 36,
                    look_kind = "text_block", button = true, font = o.font, size = o.text_size }
            end
            m.takes[#m.takes + 1] = { take = "press", parts = "result:*" }
            m.goals = { kind = "text", name = "chosen", parts = { query = o.answer }, case = "exact" }
            m.check = "on:submit"
            first = "query"
        else
            for i, f in ipairs(fields) do
                local id = f.id or ("field:" .. i)
                first = first or id
                local x, y = f.x or 250, f.y or (130 + (i - 1) * 80)
                local w, h = f.w or 300, f.h or 40
                m.parts[#m.parts + 1] = field_part(id, x, y, w, h, o)
                local t = type_take(o, f)
                t.parts = id
                m.takes[#m.takes + 1] = t
                if f.label then
                    m.parts[#m.parts + 1] = { id = "caption:" .. i, x = x, y = y - 26, w = w, h = 24, look_kind = "text_block",
                        label = f.label, font = o.font, size = R.theme.text_reply }
                end
                local a = f.answer
                if a == nil and i == 1 then a = o.answer end
                if a ~= nil then want[id] = a end
            end
            if next(want) then
                local g = copy(rules)
                g.kind, g.parts = "text", want
                m.goals = g
            end
            m.check = o.submit == "auto" and "every_change" or "on:submit"
        end
        if o.submit == "button" then
            m.parts[#m.parts + 1] = { id = "submit", x = W / 2 - 60, y = 400, w = 120, h = 34, look_kind = "text_block",
                button = true, align = "center", label = o.submit_label }
            m.takes[#m.takes + 1] = { take = "press", parts = "submit" }
        end
        local extra = {}
        for i, a in ipairs(type(o.answers) == "table" and o.answers or {}) do
            local g = copy(rules)
            g.kind = "text"
            if type(o.search) == "table" then g.name, g.case, g.match = "chosen", "exact", "whole" end
            g.parts = { [a.field or first] = a.answer }
            extra[#extra + 1] = { id = a.id or ("answer" .. i), goals = g, outcome = a.outcome }
        end
        if #extra > 0 then m.answers = extra end
        return m
    end,
    enter = function(p)
        local o = options_of("typed", p)
        local st = { results = {} }
        p.kit.text = st
        local searching = type(o.search) == "table"
        K.on(p, "type", function(pp, _, id, d)
            if searching and id == "query" then
                st.results = search_rows(o, d and d.text or "")
                return
            end
            if d and d.done and o.submit == "enter" then submit_due(pp) end
        end)
        K.on(p, "press", function(pp, _, id)
            if id == "submit" then submit_due(pp) return end
            local n = tonumber(tostring(id):match("^result:(%d+)$") or "")
            local row = n and st.results[n]
            if row then
                K.set(pp, "query", "chosen", row.id)
                K.emit(pp, "pick", id, { row = row.id })
                submit_due(pp)
            end
        end)
        K.on(p, "wrong", function(pp)
            if not o.clear_on_wrong then return end
            for _, part in ipairs(pp.make.parts or {}) do
                if part.caret then K.set(pp, part.id, "value", "") end
            end
            st.results = {}
        end)
        st.dress = function(pp, by)
            for i = 1, o.results or 0 do
                local part = by["result:" .. i]
                local row = st.results[i]
                if part then
                    if row then part.label = tostring(row.text or row.id) else part.hidden = true end
                end
            end
            if by.submit and not by.submit.label then by.submit.label = R.say_text("enter") end
        end
    end,
    tick = function(p) raise_due(p) end,
    reset = function(p)
        local st = p.kit.text
        if st then st.results, st.due = {}, false end
    end,
})

-- ── quiz ────────────────────────────────────────────────────────────────────
-- Questions on pages of `per_page`: on a page, slot Q has `question:Q` (its text, under the heading `heading`: the
-- question's category, else the round's title), and by its form:
--   choice  `choice:Q:N` (the answer: a choice's number or its text);
--   all     `choice:Q:N` picked on and off (the answer: a list of every choice that fits);
--   typed   `answer:Q`, a field (the answer: a text or a list, by the text rules);
--   judge   the given answer in the question's text, stamped `right:Q` or `wrong:Q` (the answer: true when it is
--           right);
--   browse  `item:Q` with `prev:Q` and `next:Q` through `items` ({ label, picture, id }); the item is picked by a
--           click (the answer: its number or id).
-- A page of one question with `submit = "click"` is answered by the click itself (Enter for a typed one); otherwise
-- (and for `all`) the part `submit` sends the page. A round is passed with `pass` points (0: every point); a round
-- not passed is a wrong try and begins again (`retry = "quiz"`: the quiz begins again). With `retry = "question"`, a
-- wrong answer is a wrong try at once and the question stays. Once every round is passed the quiz is solved. The
-- part `score` holds the points (`value`) and the rounds passed (`rounds`).
local SLOT_PARTS = { choice = true, answer = true, right = true, wrong = true, item = true, prev = true, ["next"] = true }

local function form_of(q)
    if q.form then return q.form end
    if q.items then return "browse" end
    if q.given ~= nil then return "judge" end
    if q.choices then return type(q.answer) == "table" and "all" or "choice" end
    return "typed"
end

local function choice_right(q, n, rules)
    if n == nil then return false end
    if type(q.answer) == "number" then return n == q.answer end
    return fits(list_of(q.choices)[n], q.answer, rules)
end

local function all_right(q, set, rules)
    local wanted = {}
    for _, a in ipairs(list_of(q.answer)) do
        if type(a) == "number" then
            wanted[a] = true
        else
            for i, c in ipairs(list_of(q.choices)) do if fits(c, a, rules) then wanted[i] = true end end
        end
    end
    for i = 1, #list_of(q.choices) do
        if (wanted[i] or false) ~= ((set or {})[i] or false) then return false end
    end
    return true
end

local QUESTION_ITEMS = {
    { id = "text", type = "text", label = "Question", help = "The question as the page shows it." },
    { id = "form", type = "choice", choices = { "choice", "all", "typed", "judge", "browse" }, label = "Form (else from its keys)",
        help = "choice: one choice clicked; all: every fitting choice picked, then submitted; typed: the answer typed; judge: a given answer stamped right or wrong; browse: items looked through and one picked (none: from the keys it has)." },
    { id = "choices", type = "list", label = "Choices", help = "The choices offered, in order." },
    { id = "answer", type = "answer", label = "Answer",
        help = "The right answer: a choice's number (a list of numbers for all), the text typed, true or false for judge, or the item's id for browse." },
    { id = "given", type = "text", label = "Given answer (judge)", help = "The answer shown to be stamped right or wrong (judge)." },
    { id = "items", type = "list", label = "Items (browse: { label, picture, id })", help = "The items browsed through, each { label, picture, id } (browse)." },
    { id = "picture", type = "picture", label = "Picture", help = "A picture shown with the question." },
    { id = "points", type = "number", default = 1, label = "Points", help = "The points a right answer gives." },
    { id = "category", type = "text", label = "Category", help = "A heading shown over the question (a topic)." },
}

-- The answer, for the solver, played page by page (R.solver.play_out): each question of the page going on answered
-- from its own answer (a choice clicked, every fitting choice picked, the answer typed, the stamp, or the item
-- browsed to and picked), then the page sent where its click does not send it.
local function quiz_page(p)
    local o = options_of("quiz", p)
    local st = p.kit.text
    if not (st and st.order and st.page) then return nil end
    if R.caption or #R.captions > 0 then return { "skip" } end
    local rules = rules_of(o)
    local rounds = type(o.rounds) == "table" and #o.rounds > 0 and o.rounds or { { questions = o.questions } }
    local out = {}
    local single = o.per_page == 1 and o.submit == "click"
    local needs_send = false
    for q = 1, o.per_page do
        local qi = st.order[(st.page - 1) * o.per_page + q]
        local item = qi and list_of(rounds[st.round].questions)[qi]
        if item then
            local f = form_of(item)
            if f == "choice" then
                local n = type(item.answer) == "number" and item.answer or nil
                if not n then for i, c in ipairs(list_of(item.choices)) do if not n and fits(c, item.answer, rules) then n = i end end end
                if not n then return nil end
                out[#out + 1] = "click puzzle:choice:" .. q .. ":" .. n
                needs_send = needs_send or not single
            elseif f == "all" then
                for i = 1, #list_of(item.choices) do
                    local want = false
                    for _, a in ipairs(list_of(item.answer)) do
                        if a == i or (type(a) ~= "number" and fits(list_of(item.choices)[i], a, rules)) then want = true end
                    end
                    local have = type(st.picks[q]) == "table" and st.picks[q][i] or false
                    if want ~= (have == true) then out[#out + 1] = "click puzzle:choice:" .. q .. ":" .. i end
                end
                needs_send = true
            elseif f == "typed" then
                local text = first_text(item.answer)
                if not text then return nil end
                if not clear_and_type(p, "answer:" .. q, text, out, o) then return nil end
                if single then out[#out + 1] = "key 13" else needs_send = true end
            elseif f == "judge" then
                out[#out + 1] = "click puzzle:" .. (item.answer and "right" or "wrong") .. ":" .. q
                needs_send = needs_send or not single
            elseif f == "browse" then
                local items = list_of(item.items)
                local want
                for i, it in ipairs(items) do
                    if item.answer == i or (type(it) == "table" and it.id ~= nil and it.id == item.answer) then want = want or i end
                end
                if not want then return nil end
                local at = st.browse[q] or 1
                for _ = 1, (want - at) % math.max(1, #items) do out[#out + 1] = "click puzzle:next:" .. q end
                out[#out + 1] = "click puzzle:item:" .. q
                needs_send = needs_send or not single
            end
        end
    end
    if needs_send then out[#out + 1] = "click puzzle:submit" end
    out[#out + 1] = "wait 200"
    return out
end
local function quiz_answer(p)
    if not (R.solver and R.solver.play_out) then return nil end
    return R.solver.play_out(p, quiz_page, 200)
end

K.preset("quiz", {
    solve = function(p) return quiz_answer(p) end,
    about = "Questions answered one page at a time: by a choice, by typing, by picking every choice that fits, by stamping a given answer right or wrong, or by browsing items and picking one; in rounds with pass marks.",
    player = "Reads each question and answers it: clicks a choice, types, picks several and submits, stamps, or browses and picks.",
    examples = { "a trivia quiz", "a test of what was learned", "an exam paper marked right or wrong",
        "a multiple-answer checklist", "picking the right photograph from a file" },
    start = { title = "Quiz", questions = { { text = "Two and two?", choices = { "Three", "Four" }, answer = 2 } } },
    schema = helped(with(with({
        { id = "questions", type = "list", by_level = true, group = "questions", label = "Questions", items = QUESTION_ITEMS },
        { id = "rounds", type = "list", by_level = true, group = "questions", label = "Rounds ({ title, questions, pass }; else one of `questions`)",
            items = { { id = "title", type = "text", help = "The round's title, shown as it begins." },
                { id = "questions", type = "list", items = QUESTION_ITEMS, help = "The round's questions, in the same form as the puzzle's." },
                { id = "pass", type = "number", min = 0, help = "Points to pass this round (none: the puzzle's pass)." } } },
        { id = "pass", type = "number", default = 0, min = 0, by_level = true, group = "passing", label = "Points to pass a round (0: all)" },
        { id = "retry", type = "choice", default = "round", choices = { "round", "quiz", "question" }, group = "passing",
            label = "A round not passed begins again; the quiz again; or each wrong answer is a wrong try" },
        { id = "order", type = "choice", default = "given", choices = { "given", "shuffled" }, by_level = true, group = "questions", label = "Order" },
        { id = "draw", type = "int", default = 0, min = 0, by_level = true, group = "questions", label = "Questions drawn from each round (0: all)" },
        { id = "per_page", type = "int", default = 1, min = 1, max = 4, group = "pages", label = "Questions to a page" },
        { id = "submit", type = "choice", default = "click", choices = { "click", "button" }, group = "pages",
            label = "A page of one is answered by its click, or by Submit" },
        { id = "submit_label", type = "text", group = "pages", label = "Submit part's label" },
        { id = "columns", type = "int", default = 1, min = 1, max = 4, group = "pages", label = "Columns of choices" },
        { id = "right_text", type = "text", group = "feedback", label = "Said when a page is right" },
        { id = "wrong_text_page", type = "text", group = "feedback", label = "Said when a page is wrong (rounds judged at their end)" },
        { id = "show_score", type = "bool", default = false, group = "feedback", label = "Score shown" },
        { id = "score_label", type = "text", default = "Score", group = "feedback", label = "Score's label" },
        { id = "stamp_right", type = "text", default = "Right", group = "pages", label = "Stamp: right" },
        { id = "stamp_wrong", type = "text", default = "Wrong", group = "pages", label = "Stamp: wrong" },
    }, TEXT_RULES), with(KEYBOARD, LOSING)), {
        questions = "The questions: { text, choices, answer, given, items, picture, points, category, form }",
        rounds = "Rounds, each { title, questions, pass }, passed in turn; none: one round of the questions",
        pass = "Points that pass a round (0: every point)",
        retry = "round: a round not passed begins again; quiz: the whole quiz begins again; question: each wrong answer is a wrong try and the question stays",
        order = "given: the questions in the order written; shuffled: in a random order (the kit's seed)",
        draw = "How many questions of each round are asked (0: all of them)",
        per_page = "Questions shown together and sent at once",
        submit = "click: a page of one question is answered by its click; button: by the Submit part",
        columns = "Columns the choices are laid out in",
        right_text = "A line said when a page is answered right",
        wrong_text_page = "A line said when a page is answered wrong (when rounds are judged at their end)",
        stamp_right = "The label of the stamp for a right given answer",
        stamp_wrong = "The label of the stamp for a wrong given answer",
    }),
    expand = function(o)
        local rounds = type(o.rounds) == "table" and #o.rounds > 0 and o.rounds or { { questions = o.questions } }
        local most, forms = 0, {}
        for _, r in ipairs(rounds) do
            for _, q in ipairs(list_of(r.questions)) do
                forms[form_of(q)] = true
                if q.choices then most = math.max(most, #q.choices) end
            end
        end
        local m = { parts = {}, takes = {}, reset = KEEP_COUNTS, lose = lose_of(o), check = "on:submit",
            goals = { kind = "compare", part = "score", name = "rounds", at_least = #rounds } }
        local per = o.per_page
        local top, bottom = 96, 390
        local band = math.floor((bottom - top) / per)
        local function add(t) m.parts[#m.parts + 1] = t end
        add({ id = "heading", x = 40, y = 74, w = W - 80, h = 22, look_kind = "text_block", align = "center", size = R.theme.text_reply,
            text_color = R.theme.scene_title, font = o.font })
        add({ id = "score", x = W - 200, y = 74, w = 160, h = 22, look_kind = "text_block", align = "right", size = R.theme.text_reply,
            value = 0, values = { rounds = 0 }, font = o.font })
        for q = 1, per do
            local y0 = top + (q - 1) * band
            local qh = per == 1 and 70 or math.max(24, math.floor(band * 0.35))
            add({ id = "question:" .. q, x = 60, y = y0, w = W - 120, h = qh, look_kind = "text_block", font = o.font,
                size = o.text_size, valign = "top" })
            local y1 = y0 + qh + 6
            local room = band - qh - 10
            if forms.choice or forms.all then
                local cols = o.columns
                local rows = math.max(1, math.ceil(most / cols))
                local ch = math.max(18, math.min(36, math.floor(room / rows) - 6))
                local cw = math.floor((per == 1 and 520 or (W - 160)) / cols) - 8
                local x0 = per == 1 and (W / 2 - 260) or 80
                for n = 1, most do
                    local r, c = math.floor((n - 1) / cols), (n - 1) % cols
                    add({ id = "choice:" .. q .. ":" .. n, x = x0 + c * (cw + 8), y = y1 + r * (ch + 6), w = cw, h = ch,
                        look_kind = "text_block", button = true, font = o.font, size = math.min(o.text_size, ch - 8) })
                end
            end
            if forms.typed then
                add(field_part("answer:" .. q, W / 2 - 150, y1, 300, math.min(40, room), o))
                local t = type_take(o)
                t.parts = "answer:" .. q
                m.takes[#m.takes + 1] = t
            end
            if forms.judge then
                add({ id = "right:" .. q, x = W / 2 - 150, y = y1, w = 140, h = math.min(40, room), look_kind = "text_block",
                    color = R.theme.success, text_color = R.theme.accent_text, button = true, align = "center", label = o.stamp_right })
                add({ id = "wrong:" .. q, x = W / 2 + 10, y = y1, w = 140, h = math.min(40, room), look_kind = "text_block",
                    color = R.theme.danger, text_color = R.theme.accent_text, button = true, align = "center", label = o.stamp_wrong })
            end
            if forms.browse then
                local ih = math.max(40, math.min(160, room))
                add({ id = "item:" .. q, x = W / 2 - 100, y = y1, w = 200, h = ih, look_kind = "text_block",
                    button = true, align = "center", font = o.font })
                add({ id = "prev:" .. q, x = W / 2 - 170, y = y1 + ih / 2 - 20, w = 50, h = 40, look_kind = "text_block",
                    button = true, align = "center", label = "<" })
                add({ id = "next:" .. q, x = W / 2 + 120, y = y1 + ih / 2 - 20, w = 50, h = 40, look_kind = "text_block",
                    button = true, align = "center", label = ">" })
            end
        end
        add({ id = "submit", x = W / 2 - 60, y = 400, w = 120, h = 34, look_kind = "text_block", button = true,
            align = "center", label = o.submit_label })
        m.takes[#m.takes + 1] = { take = "press", parts = { "choice:*", "right:*", "wrong:*", "item:*", "prev:*", "next:*", "submit" } }
        return m
    end,
    enter = function(p)
        local o = options_of("quiz", p)
        local rules = rules_of(o)
        local rounds = type(o.rounds) == "table" and #o.rounds > 0 and o.rounds or { { questions = o.questions } }
        local st = {}
        p.kit.text = st
        local function slots_now()
            local out = {}
            for q = 1, o.per_page do
                local qi = st.order[(st.page - 1) * o.per_page + q]
                out[q] = qi and list_of(rounds[st.round].questions)[qi] or nil
            end
            return out
        end
        local function immediate()
            local s = slots_now()
            return o.per_page == 1 and o.submit == "click" and s[1] and form_of(s[1]) ~= "all"
        end
        local function clear_page()
            st.picks, st.browse = {}, {}
            for q = 1, o.per_page do K.set(p, "answer:" .. q, "value", "") end
        end
        local function begin_round(n)
            st.round, st.page, st.round_score = n, 1, 0
            local qs = list_of(rounds[n].questions)
            local order = {}
            for i = 1, #qs do order[i] = i end
            if o.order == "shuffled" then K.shuffle(order) end
            if (o.draw or 0) > 0 then for i = #order, o.draw + 1, -1 do order[i] = nil end end
            st.order = order
            local total = 0
            for _, qi in ipairs(order) do total = total + (qs[qi].points or 1) end
            local pass = rounds[n].pass or o.pass
            st.round_pass = (pass and pass > 0) and pass or total
            clear_page()
        end
        local function begin()
            st.score, st.passed = 0, 0
            st.due = false
            K.set(p, "score", "value", 0)
            K.set(p, "score", "rounds", 0)
            begin_round(1)
        end
        st.begin = begin
        local function right(q, item)
            local f = form_of(item)
            local pick = st.picks[q]
            if f == "choice" then return choice_right(item, pick, rules)
            elseif f == "all" then return all_right(item, pick, rules)
            elseif f == "typed" then return fits(K.get(p, "answer:" .. q), item.answer, rules)
            elseif f == "judge" then return pick ~= nil and pick == (item.answer and "right" or "wrong")
            elseif f == "browse" then
                if pick == nil then return false end
                local it = list_of(item.items)[pick]
                return pick == item.answer or (it ~= nil and it.id ~= nil and it.id == item.answer)
            end
            return false
        end
        local function answered(q, item)
            local f = form_of(item)
            if f == "typed" then return tostring(K.get(p, "answer:" .. q) or "") ~= "" end
            if f == "all" then return true end
            return st.picks[q] ~= nil
        end
        local function end_round()
            if st.round_score >= st.round_pass then
                st.passed = st.passed + 1
                K.set(p, "score", "rounds", st.passed)
                if st.round < #rounds then begin_round(st.round + 1) else submit_due(p) end
                return
            end
            K.wrong(p)
            if R.puzzle ~= p or p.solving then return end
            if o.retry == "quiz" then
                p.reset()
            else
                st.score = st.score - st.round_score
                K.set(p, "score", "value", st.score)
                begin_round(st.round)
            end
        end
        local function send()
            local slots = slots_now()
            for q, item in pairs(slots) do if not answered(q, item) then return end end
            local all, pts = true, 0
            for q, item in pairs(slots) do
                if right(q, item) then pts = pts + (item.points or 1) else all = false end
            end
            if o.retry == "question" and not all then
                K.wrong(p)
                for q, item in pairs(slots) do if not right(q, item) then st.picks[q] = nil K.set(p, "answer:" .. q, "value", "") end end
                return
            end
            if all and o.right_text then neo.say("player", o.right_text) end
            if not all and o.wrong_text_page then neo.say("player", o.wrong_text_page) end
            st.score, st.round_score = st.score + pts, st.round_score + pts
            K.set(p, "score", "value", st.score)
            st.page = st.page + 1
            clear_page()
            if (st.page - 1) * o.per_page >= #st.order then end_round() end
        end
        K.on(p, "press", function(pp, _, id)
            if R.puzzle ~= pp or pp.solving then return end
            local slots = slots_now()
            if id == "submit" then send() return end
            local q, n = tostring(id):match("^choice:(%d+):(%d+)$")
            if q then
                q, n = tonumber(q), tonumber(n)
                local item = slots[q]
                if not item then return end
                if form_of(item) == "all" then
                    st.picks[q] = st.picks[q] or {}
                    st.picks[q][n] = not st.picks[q][n] or nil
                else
                    st.picks[q] = n
                    if immediate() then send() end
                end
                return
            end
            local what, qs = tostring(id):match("^(%a+):(%d+)$")
            q = tonumber(qs or "")
            local item = q and slots[q]
            if not item then return end
            if what == "right" or what == "wrong" then
                st.picks[q] = what
                if immediate() then send() end
            elseif what == "prev" or what == "next" then
                local count = #list_of(item.items)
                if count > 0 then
                    local at = st.browse[q] or 1
                    at = what == "next" and (at % count + 1) or ((at - 2) % count + 1)
                    st.browse[q] = at
                end
            elseif what == "item" then
                st.picks[q] = st.browse[q] or 1
                if immediate() then send() end
            end
        end)
        K.on(p, "type", function(pp, _, id, d)
            if d and d.done and tostring(id):match("^answer:") and immediate() then send() end
        end)
        st.dress = function(pp, by)
            local slots = slots_now()
            local head
            for q = 1, o.per_page do
                local item = slots[q]
                local f = item and form_of(item)
                local qpart = by["question:" .. q]
                if qpart then
                    if item then
                        local text = tostring(item.text or "")
                        if f == "judge" then text = text .. "\n" .. tostring(item.given) end
                        qpart.label = text
                        head = head or item.category
                    else
                        qpart.hidden = true
                    end
                end
                for id, part in pairs(by) do
                    local fam, qq, n = id:match("^(%a+):(%d+):?(%d*)$")
                    if fam and tonumber(qq) == q and SLOT_PARTS[fam] then
                        local show = item ~= nil
                        if fam == "choice" then
                            local c = item and list_of(item.choices)[tonumber(n)]
                            show = show and (f == "choice" or f == "all") and c ~= nil
                            if show then
                                part.label = tostring(c)
                                local pick = st.picks[q]
                                if (f == "all" and type(pick) == "table" and pick[tonumber(n)]) or (f == "choice" and pick == tonumber(n)) then
                                    part.selected = true
                                end
                            end
                        elseif fam == "answer" then
                            show = show and f == "typed"
                        elseif fam == "right" or fam == "wrong" then
                            show = show and f == "judge"
                            if show and st.picks[q] == fam then part.selected = true end
                        elseif fam == "item" or fam == "prev" or fam == "next" then
                            show = show and f == "browse"
                            if show and fam == "item" then
                                local at = st.browse[q] or 1
                                local it = list_of(item.items)[at] or {}
                                part.label = it.label and tostring(it.label) or nil
                                if it.picture then part.picture = it.picture end
                                if st.picks[q] == at then part.selected = true end
                            end
                        end
                        if not show then part.hidden = true end
                    end
                end
            end
            if by.heading then
                local text = head or rounds[st.round].title
                if text then by.heading.label = tostring(text) else by.heading.hidden = true end
            end
            if by.score then
                if o.show_score then by.score.label = tostring(o.score_label) .. ": " .. tostring(st.score) else by.score.hidden = true end
            end
            if by.submit then
                if immediate() then by.submit.hidden = true elseif not by.submit.label then by.submit.label = R.say_text("enter") end
            end
        end
        begin()
    end,
    tick = function(p) raise_due(p) end,
    reset = function(p)
        local st = p.kit.text
        if st and st.begin then st.begin() end
    end,
})

-- ── chat ────────────────────────────────────────────────────────────────────
-- A typed conversation: the player types into `entry` and sends with Enter; the transcript `transcript` shows the
-- lines. Each node ({ id, say, replies, fallback, set, outcome }) says its lines as it is reached; a message is
-- matched against the node's replies in order ({ keywords (a list, or a text with commas; "*" matches anything),
-- match = any|all, say, set, outcome, go }); the first that fits answers and goes on. A message nothing fits is a
-- miss: the node's `fallback` (else the chat's) is said, and an error counted (`misses` to lose). A node's `outcome`
-- (solve, lose, leave, a flag...) runs as it is reached; reaching `solve_at` solves. The transcript's value `node` is
-- the node reached.
local function keywords_of(r)
    local k = r.keywords
    if type(k) == "string" then
        local out = {}
        for w in k:gmatch("[^,]+") do out[#out + 1] = w end
        return out
    end
    return list_of(k)
end

local function nodes_by_id(nodes)
    local out, first = {}, nil
    if type(nodes) ~= "table" then return out end
    if #nodes > 0 then
        for i, n in ipairs(nodes) do
            local id = n.id or tostring(i)
            out[id] = n
            first = first or id
        end
    else
        for id, n in pairs(nodes) do out[id] = n end
    end
    return out, first
end

-- The answer, for the solver: the shortest way through the nodes from the one reached to the node that solves, each
-- step a message made of its reply's keywords (all of them where every one is needed) that no reply listed before
-- it would take; typed and sent with Enter.
local function chat_answer(p)
    local o = options_of("chat", p)
    if not o.solve_at then return nil end
    local nodes, first = nodes_by_id(o.nodes)
    local from = K.get(p, "transcript", "node")
    if from == nil or from == "" then from = o.start or first end
    local rule = { match = o.keywords_by == "within" and "within" or "word", punctuation = "ignore" }
    local function hit(text, r)
        local ks = keywords_of(r)
        if #ks == 0 then return false end
        local any = r.match ~= "all"
        for _, k in ipairs(ks) do
            local ok = k == "*" or fits(text, k, rule)
            if any and ok then return true end
            if not any and not ok then return false end
        end
        return not any
    end
    local function message(node, r)
        local ks = keywords_of(r)
        local tries = {}
        if r.match == "all" then tries[1] = table.concat(ks, " ") else for _, k in ipairs(ks) do tries[#tries + 1] = k == "*" and "yes" or k end end
        for _, text in ipairs(tries) do
            for _, other in ipairs(list_of(node.replies)) do
                if hit(text, other) then
                    if other == r then return text end
                    break
                end
            end
        end
        return nil
    end
    local prev, queue, head = { [from] = false }, { from }, 1
    while queue[head] and prev[o.solve_at] == nil do
        local id = queue[head]
        head = head + 1
        local node = nodes[id] or {}
        for _, r in ipairs(list_of(node.replies)) do
            if r.go and prev[r.go] == nil then
                local text = message(node, r)
                if text then
                    prev[r.go] = { id, text }
                    queue[#queue + 1] = r.go
                end
            end
        end
    end
    if prev[o.solve_at] == nil then return nil end
    local steps, at = {}, o.solve_at
    while prev[at] do
        table.insert(steps, 1, prev[at][2])
        at = prev[at][1]
    end
    local out = {}
    for _, text in ipairs(steps) do
        out[#out + 1] = "type " .. text
        out[#out + 1] = "key 13"
        out[#out + 1] = "wait 100"
    end
    out[#out + 1] = "wait 200"
    return out
end

K.preset("chat", {
    solve = function(p) return chat_answer(p) end,
    about = "A typed conversation: the player types messages and the other side answers by keywords, node by node.",
    player = "Types messages and presses Enter, finding the words that get answers until the chat reaches its end.",
    examples = { "a chat on a computer", "an instant messenger", "a terminal that answers commands",
        "a riddle answered by typing" },
    start = { title = "Chat", solve_at = "end", nodes = { { id = "start", say = "Who is this?",
        replies = { { keywords = "detective", go = "end" } } }, { id = "end", say = "Oh, hello." } } },
    schema = helped(with({
        { id = "nodes", type = "list", group = "chat", label = "Nodes ({ id, say, replies, fallback, set, outcome })",
            items = {
                { id = "id", type = "text", help = "The node's name, which replies go to." },
                { id = "say", type = "list", help = "The lines the other side writes as the node is reached." },
                { id = "fallback", type = "text", help = "Written when no reply of this node fits (none: the puzzle's)." },
                { id = "set", type = "list", help = "Flags set as the node is reached (names, or names and values)." },
                { id = "outcome", type = "function", form = "list", help = "What happens as the node is reached (an outcome)." },
                { id = "replies", type = "list", help = "What the player's messages are answered with here: the first that fits is taken.", items = {
                    { id = "keywords", type = "list", help = "The words that make the reply fit (a list, or a text with commas; * fits anything)." },
                    { id = "match", type = "choice", choices = { "any", "all" }, help = "any: one keyword is enough; all: every keyword must be there." },
                    { id = "say", type = "list", help = "The lines written back." },
                    { id = "set", type = "list", help = "Flags set when it fits (names, or names and values)." },
                    { id = "go", type = "text", help = "The node it goes to (none: the node stays)." },
                    { id = "outcome", type = "function", form = "list", help = "What happens when it fits (an outcome)." } } },
            } },
        { id = "start", type = "text", group = "chat", label = "First node (else the first listed)" },
        { id = "solve_at", type = "text", group = "chat", label = "Solved on reaching this node" },
        { id = "fallback", type = "text", group = "chat", label = "Said when nothing fits" },
        { id = "keywords_by", type = "choice", default = "word", choices = { "word", "within" }, group = "chat",
            label = "A keyword is found as a word, or anywhere" },
        { id = "with", type = "text", group = "transcript", label = "The one chatted with (a character's id)" },
        { id = "name", type = "text", group = "transcript", label = "Their name in the transcript (else the character's)" },
        { id = "you", type = "text", default = "You", group = "transcript", label = "The player's name in the transcript" },
        { id = "you_color", type = "text", default = "sky", group = "transcript", label = "The player's color" },
        { id = "other_color", type = "text", default = "cream", group = "transcript", label = "Their color" },
        { id = "transcript_color", type = "text", default = "night", group = "transcript", label = "Transcript's color" },
        { id = "misses", type = "int", default = 0, min = 0, by_level = true, group = "losing", label = "Lost after misses (0: never)" },
        { id = "on_lose", type = "function", form = "list", group = "losing", label = "Outcome on losing (else it resets)" },
    }, with(KEYBOARD, { { id = "clear_on_send", type = "bool", default = true, group = "field", label = "Entry cleared once sent" } })), {
        nodes = "The chat's nodes: { id, say, replies, fallback, set, outcome }; a reply is { keywords, match, say, set, outcome, go }",
        start = "The node the chat begins at (else the first listed)",
        solve_at = "The chat is solved when it reaches this node",
        fallback = "Said when nothing fits a message (a node's own fallback comes first)",
        keywords_by = "word: a keyword must be a word of the message; within: it may be anywhere in it",
        with = "The character chatted with: their name heads their lines",
        name = "Their name in the transcript, in place of the character's",
        you = "The player's name in the transcript",
        you_color = "The color of the player's lines",
        other_color = "The color of their lines",
        transcript_color = "The color of the transcript's box",
        clear_on_send = "The entry is emptied once a message is sent",
    }),
    expand = function(o)
        local m = { reset = KEEP_COUNTS, lose = lose_of(o), check = "every_change" }
        m.parts = {
            { id = "transcript", x = 60, y = 80, w = W - 120, h = 270, look_kind = "transcript", color = o.transcript_color,
                font = o.font, size = o.text_size, you_color = o.you_color, other_color = o.other_color, values = { node = "" } },
            field_part("entry", 60, 360, W - 120, 36, o),
        }
        local t = type_take(o)
        t.parts = "entry"
        m.takes = { t }
        if o.solve_at then m.goals = { kind = "values", parts = { transcript = o.solve_at }, name = "node" } end
        return m
    end,
    enter = function(p)
        local o = options_of("chat", p)
        local nodes, first = nodes_by_id(o.nodes)
        local st = {}
        p.kit.text = st
        local other = o.name or (o.with and R.character(o.with).name) or ""
        local function add(who, text)
            if text == nil or text == "" then return end
            st.lines[#st.lines + 1] = { who = who, name = who == "you" and o.you or other, text = tostring(text) }
        end
        local function reach(id)
            local node = nodes[id]
            if not node then
                R.log("kit: chat " .. tostring(p.def.id) .. " has no node " .. tostring(id))
                return
            end
            st.node = id
            for _, line in ipairs(list_of(node.say)) do add("other", line) end
            R.set_flags(node.set)
            K.set(p, "transcript", "node", id)
            if node.outcome ~= nil then K.run_outcome(p, node.outcome) end
        end
        local function hit(text, r)
            local ks = keywords_of(r)
            if #ks == 0 then return false end
            local rule = { match = o.keywords_by == "within" and "within" or "word", punctuation = "ignore" }
            local any = r.match ~= "all"
            for _, k in ipairs(ks) do
                local ok = k == "*" or fits(text, k, rule)
                if any and ok then return true end
                if not any and not ok then return false end
            end
            return not any
        end
        local function send(text)
            if text == nil or norm(text, {}) == "" then return end
            add("you", text)
            local node = nodes[st.node] or {}
            for _, r in ipairs(list_of(node.replies)) do
                if hit(text, r) then
                    for _, line in ipairs(list_of(r.say)) do add("other", line) end
                    R.set_flags(r.set)
                    if r.outcome ~= nil then K.run_outcome(p, r.outcome) end
                    if R.puzzle == p and not p.solving and r.go then reach(r.go) end
                    return
                end
            end
            add("other", node.fallback or o.fallback)
            K.error(p)
        end
        local function begin()
            st.lines, st.node = {}, nil
            reach(o.start or first)
        end
        st.begin = begin
        K.on(p, "type", function(pp, _, id, d)
            if id ~= "entry" or not (d and d.done) then return end
            send(d.text)
            if o.clear_on_send and R.puzzle == pp then K.set(pp, "entry", "value", "") end
        end)
        begin()
    end,
    reset = function(p)
        local st = p.kit.text
        if st and st.begin then st.begin() end
    end,
})

-- ── scored_talk ─────────────────────────────────────────────────────────────
-- A conversation in the puzzle: the game's (`conversation`, by id) or one given in place (`nodes`, `start`, `with`),
-- in NEO's form; replies (and nodes) may carry `points`. Lines are said as captions; the replies the node offers
-- are the parts `reply:1` to `reply:N` once they are done. At the conversation's end the points (the part `score`)
-- are judged: `pass` reached solves (`on_pass`, else solve); else `on_fail` runs (else a wrong try), and the talk
-- begins again. With `cards` it is a deduction board instead: cards `card:ID` joined by clicking or dragging one to
-- another, judged on the Try part (`accuse_label`): `accuse` names the pairs that must be joined (`only`: no others).
local function talk_conv(o)
    if o.conversation and R.D.conversations[o.conversation] then return R.D.conversations[o.conversation] end
    if o.conversation then R.log("kit: scored_talk: no conversation named " .. tostring(o.conversation)) end
    local nodes = nodes_by_id(o.nodes)
    return { nodes = nodes, start = o.start, with = o.with }
end

-- The answer, for the solver: on a deduction board, each pair to accuse joined (one card clicked, then the other)
-- and Try; in a talk, played (R.solver.play_out): lines skipped, and of the replies offered the one with the most
-- points that can still follow it (its own, its node's and the best way on, looked ahead through the nodes).
local function talk_answer(p)
    local o = options_of("scored_talk", p)
    if type(o.cards) == "table" and #o.cards > 0 then
        local out = {}
        for _, pr in ipairs(type(o.accuse) == "table" and o.accuse or {}) do
            out[#out + 1] = "click puzzle:card:" .. tostring(pr[1])
            out[#out + 1] = "click puzzle:card:" .. tostring(pr[2])
        end
        return K.solve_try(out)
    end
    if not (R.solver and R.solver.play_out) then return nil end
    local conv = talk_conv(o)
    local nodes = conv.nodes or {}
    local memo = {}
    local function best_from(name, depth)
        if name == nil or name == "end" or depth > 16 then return 0 end
        if memo[name] then return memo[name] end
        memo[name] = 0
        local node = nodes[name]
        if not node then return 0 end
        local best
        for _, r in ipairs(type(node.replies) == "table" and node.replies or {}) do
            local v = (r.points or 0) + ((r.done or r.go == "end") and 0 or (r.go and best_from(r.go, depth + 1) or 0))
            if not best or v > best then best = v end
        end
        if not best and node.go then best = best_from(node.go, depth + 1) end
        memo[name] = (node.points or 0) + (best or 0)
        return memo[name]
    end
    local function decide(pp)
        local st = pp.kit.text
        if not st then return nil end
        if R.caption or #R.captions > 0 then return { "skip" } end
        if st.phase ~= "replies" then return { "wait 100" } end
        local pick, value
        for k, shown in ipairs(st.visible()) do
            local r = shown.reply
            local v = (r.points or 0) + ((r.done or r.go == "end") and 0 or (r.go and best_from(r.go, 0) or 0))
            if k <= o.max_replies and (not value or v > value) then pick, value = k, v end
        end
        if not pick then return { "wait 100" } end
        return { "click puzzle:reply:" .. pick, "wait 100" }
    end
    return R.solver.play_out(p, decide, 200)
end

K.preset("scored_talk", {
    solve = function(p) return talk_answer(p) end,
    about = "A conversation whose replies carry points, judged against a pass mark at its end; or a deduction board of cards linked to make an accusation.",
    player = "Chooses replies that win the other over; or joins cards (a suspect to a motive, a clue) and accuses.",
    examples = { "an interview to win someone's trust", "a persuasion", "a job interview", "an interrogation",
        "an accusation board" },
    start = { title = "Witness", with = "narrator", pass = 1, nodes = { start = { say = "Yes?",
        replies = { { text = "Please help me.", points = 1, done = true }, { text = "Never mind.", done = true } } } } },
    schema = helped({
        { id = "conversation", type = "text", group = "talk", label = "A conversation of the game's (its id)" },
        { id = "nodes", type = "list", group = "talk", label = "Or its nodes, in the conversation's form (replies with points)" },
        { id = "start", type = "text", group = "talk", label = "First node" },
        { id = "with", type = "text", group = "talk", label = "Who speaks (a character's id)" },
        { id = "pass", type = "number", default = 1, by_level = true, group = "passing", label = "Points to pass" },
        { id = "on_pass", type = "function", form = "list", group = "passing", label = "Outcome on passing (else solved)" },
        { id = "on_fail", type = "function", form = "list", group = "passing", label = "Outcome on failing (else a wrong try)" },
        { id = "max_replies", type = "int", default = 6, min = 1, max = 10, group = "talk", label = "Most replies offered at once" },
        { id = "show_score", type = "bool", default = false, group = "talk", label = "Score shown" },
        { id = "score_label", type = "text", default = "Score", group = "talk", label = "Score's label" },
        { id = "cards", type = "list", group = "board", label = "Deduction board cards ({ id, label, picture, x, y, w, h })",
            items = { { id = "id", type = "text", help = "The card's id: its part is card:ID, named in accuse." },
                { id = "label", type = "text", help = "The card's text." },
                { id = "picture", type = "picture", help = "The card's picture." },
                { id = "x", type = "int", help = "The card's left edge, in the puzzle's points." },
                { id = "y", type = "int", help = "The card's top edge, in the puzzle's points." },
                { id = "w", type = "int", help = "The card's width, in points." },
                { id = "h", type = "int", help = "The card's height, in points." } } },
        { id = "accuse", type = "list", by_level = true, group = "board", label = "Pairs of cards joined to accuse ({ { A, B } })" },
        { id = "only", type = "bool", default = true, group = "board", label = "No other links" },
        { id = "accuse_label", type = "text", default = "Accuse", group = "board", label = "Try part's label" },
        { id = "tries", type = "int", default = 0, min = 0, by_level = true, group = "losing", label = "Lost after wrong tries (0: never)" },
        { id = "on_lose", type = "function", form = "list", group = "losing", label = "Outcome on losing (else it resets)" },
        { id = "font", type = "choice", default = "arial", choices = FONTS, group = "look", label = "Typeface" },
        { id = "text_size", type = "int", default = 16, min = 6, group = "look", label = "Text size" },
    }, {
        conversation = "One of the game's conversations, by id; its replies (and nodes) may carry points",
        nodes = "Or the conversation's nodes given here, in the conversation's form",
        start = "The node it begins at",
        with = "The character who speaks the lines",
        pass = "Points needed by the end of the conversation",
        on_pass = "What happens on passing (else it is solved)",
        on_fail = "What happens on failing (else a wrong try); the conversation then begins again",
        max_replies = "The most replies shown at once",
        cards = "The deduction board's cards: { id, label, picture, x, y, w, h }; given, the puzzle is a board",
        accuse = "The pairs of cards (by id) that must be joined",
        only = "No other cards may be joined",
        accuse_label = "The label of the part that accuses",
    }),
    expand = function(o)
        local m = { parts = {}, takes = {}, reset = KEEP_COUNTS, lose = lose_of(o) }
        if type(o.cards) == "table" and #o.cards > 0 then
            local cols = math.min(4, #o.cards)
            for i, c in ipairs(o.cards) do
                local r, k = math.floor((i - 1) / cols), (i - 1) % cols
                m.parts[i] = { id = "card:" .. tostring(c.id or i), x = c.x or (80 + k * 170), y = c.y or (100 + r * 130),
                    w = c.w or 150, h = c.h or 100, look_kind = "text_block", button = true, align = "center",
                    label = c.label, picture = c.picture, font = o.font, size = o.text_size }
            end
            m.takes[1] = { take = "connect", parts = "card:*", from = "card:*", to = "card:*", mode = "many" }
            local pairs_ = {}
            for i, pr in ipairs(type(o.accuse) == "table" and o.accuse or {}) do
                pairs_[i] = { "card:" .. tostring(pr[1]), "card:" .. tostring(pr[2]) }
            end
            m.goals = { kind = "links", pairs = pairs_, only = o.only }
            m.check = "try"
            m.try_label = o.accuse_label
            return m
        end
        for i = 1, o.max_replies do
            m.parts[i] = { id = "reply:" .. i, x = 60, y = 90 + (i - 1) * 46, w = W - 120, h = 40, look_kind = "text_block",
                button = true, font = o.font, size = o.text_size }
        end
        m.parts[#m.parts + 1] = { id = "score", x = W - 200, y = 50, w = 160, h = 22, look_kind = "text_block", align = "right",
            size = R.theme.text_reply, value = 0, font = o.font }
        m.takes[1] = { take = "press", parts = "reply:*" }
        m.check = "on:submit"
        m.goals = { kind = "compare", part = "score", at_least = o.pass }
        if o.on_fail ~= nil then
            m.answers = { { id = "fail", goals = { kind = "compare", part = "score", below = o.pass }, outcome = o.on_fail, again = true } }
        end
        return m
    end,
    enter = function(p)
        local o = options_of("scored_talk", p)
        local st = { run = 0 }
        p.kit.text = st
        if type(o.cards) == "table" and #o.cards > 0 then
            if p.def.try_label == nil then K.lend(p, "try_label", o.accuse_label) end
            return
        end
        local conv = talk_conv(o)
        local function visible(node)
            local out = {}
            for i, r in ipairs(type(node and node.replies) == "table" and node.replies or {}) do
                local key = tostring(st.node) .. "/" .. i
                if (not r.when or R.value(r.when, r)) and not (r.once and st.said[key]) then out[#out + 1] = { reply = r, key = key } end
            end
            return out
        end
        local function add_points(n)
            if not n then return end
            st.score = st.score + n
            K.set(p, "score", "value", st.score)
        end
        local finish, after_node
        local function reach(name)
            if name == nil or name == "end" then return finish() end
            local node = conv.nodes and conv.nodes[name]
            if not node then
                R.log("kit: scored_talk " .. tostring(p.def.id) .. " has no node " .. tostring(name))
                return finish()
            end
            st.node, st.phase = name, "lines"
            R.set_flags(node.set)
            add_points(node.points)
            if node.run then R.run(node.run, node) end
            R.queue_lines(node.say, conv)
            st.after = after_node
        end
        after_node = function()
            local node = conv.nodes[st.node]
            if #visible(node) > 0 then
                st.phase = "replies"
            elseif node.go then
                reach(node.go)
            else
                finish()
            end
        end
        finish = function()
            st.phase, st.after = "done", nil
            submit_due(p)
        end
        st.choose = function(n)
            if st.phase ~= "replies" then return end
            local shown = visible(conv.nodes[st.node])[n]
            if not shown then return end
            local r = shown.reply
            st.said[shown.key] = true
            st.phase = "lines"
            if not r.quiet then neo.say("player", r[1] or r.text) end
            add_points(r.points)
            R.set_flags(r.set)
            if r.run then R.run(r.run, r) end
            R.queue_lines(r.say, conv)
            st.after = function()
                if r.done or r.go == "end" then finish()
                elseif r.go then reach(r.go)
                else after_node() end
            end
        end
        st.begin = function()
            st.run = st.run + 1
            st.score, st.said, st.after, st.due = 0, {}, nil, false
            K.set(p, "score", "value", 0)
            reach(o.start or conv.start or "start")
        end
        st.visible = function() return visible(conv.nodes and conv.nodes[st.node]) end
        K.on(p, "press", function(pp, _, id)
            local n = tonumber(tostring(id):match("^reply:(%d+)$") or "")
            if n and st.choose then st.choose(n) end
        end)
        st.dress = function(pp, by)
            local list = (st.phase == "replies" and not R.caption and #R.captions == 0) and st.visible() or {}
            for i = 1, o.max_replies do
                local part = by["reply:" .. i]
                if part then
                    local shown = list[i]
                    if shown then part.label = tostring(shown.reply[1] or shown.reply.text or "") else part.hidden = true end
                end
            end
            if by.score then
                if o.show_score then by.score.label = tostring(o.score_label) .. ": " .. tostring(st.score) else by.score.hidden = true end
            end
        end
        st.begin()
    end,
    tick = function(p)
        local st = p.kit.text
        if not st or not st.begin then return end
        if st.after and not R.caption and #R.captions == 0 then
            local f = st.after
            st.after = nil
            f()
        end
        if st.due then
            local run = st.run
            raise_due(p)
            if R.puzzle == p and not p.solving and st.run == run then p.reset() end
        end
    end,
    reset = function(p)
        local st = p.kit.text
        if st and st.begin then st.begin() end
    end,
})
end
