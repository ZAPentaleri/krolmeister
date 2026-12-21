-- Part of the Krolmeister Project (2019-2026). MIT license.
-- The Sealed Floor: shared helpers. Everything the game's other scripts use is kept in the table E.

E = {}

-- ── saying and sounds ───────────────────────────────────────────────────────
function E.thinks(text) neo.say("player", text) end

-- A sound effect with its caption (the caption is how a sound is heard with the sound off).
function E.sfx(name, caption)
    neo.sound("sounds/" .. name .. ".wav")
    if caption then neo.say("narrator", "[" .. caption .. "]") end
end

-- A line heard through a speaking tube: the speaker's own voice, narrowed and hollow.
function E.tube(who, text) neo.say(who, text, { filter = "intercom" }) end

-- ── the story's own state ───────────────────────────────────────────────────
function E.act() return neo.var.act or 0 end

-- Days of the clock: 1 Friday, 2 Saturday, 3 Sunday.
E.FRI, E.SAT, E.SUN = 1, 2, 3

-- Several flags at once: E.all("a", "b") is true when every one is set.
function E.all(...)
    for _, name in ipairs({ ... }) do
        if not neo.flag[name] then return false end
    end
    return true
end

-- ── the journal ─────────────────────────────────────────────────────────────
E.J = {
    "Friday night: a crash at the cable car station. Somebody's light, then dark.",
    "The car is out. Police will come on the first car up. Grandpa is stuck in Grauwies.",
    "A poker jammed in the drive gear: silver handle, the hotel's crest. Not an accident.",
    "1926: the Glacier Necklace vanished from Suite 21, bolted from inside. Felix Brandt, 17, had the passkey. Fired.",
    "Then and now: the bell board used to stand in the lobby; a hatch in the dining room; marks on the roof chimneys; a tube by the card table.",
    "Snow came off the roof right where I'd been standing. Small boot prints on the outer stair.",
    "Someone tried to pick the sealed door's lock. Paula will open it at midnight.",
    "The will: \"read the way up the Grat as I marked it.\" The bar map's second mark was painted by her father.",
    "The floor is open. Maren's letter: \"I kept what I found and I kept quiet. Read everything.\"",
    "Her margins for 9 January 1926, minute by minute. \"F. was with me at the desk.\" Felix had an alibi.",
    "Letter 6 was in Dr. Vogt's pocket. He's given it back.",
    "Photographs of a girl outside ROTH, CLOCKS, KESSELBRUNN. An adoption note: Ida, September 1926.",
    "3 a.m.: someone on the floor. The cupboard dragged off a plastered hatch; the 23:00 card torn away; a pearl earring.",
    "Paula's key was back on the wrong hook. Celeste paid Paula for \"first look\" at the floor.",
    "The car runs again. It goes down empty and comes back at seven with the police.",
    "The suite's poker hook is empty.",
    "The red arrow is the dumbwaiter. From Suite 21 it climbs to the third floor.",
    "Aurelius was gone 23:15 to 23:32: just time to climb, hide it, and come down.",
    "In her 06:10 photo, the window-seat board sits high.",
    "Celeste burned the papers. My camera saw it all.",
    "The glass plates: every page, and Aurelius's letterhead: a star over a wave. Celeste's ring.",
    "The red arrow at 21 again. The necklace came down to the dining room hatch.",
    "Case closed: Felix Brandt cleared after a hundred years.",
}
function E.journal(n) neo.journal.add("j" .. n, E.J[n]) end

-- ── photographs: the camera in hand, used on a place ────────────────────────
-- A photo is a journal entry with its picture (where one is drawn) and a text alternative; its flag is its id.
function E.photo(id, text, picture, alt)
    local first = not neo.flag[id]
    neo.flag[id] = true
    neo.journal.add(id, "Photo: " .. text, { photo = picture, alt = alt })
    if first then E.sfx("crank") end
    return first
end

-- ── events: what happens once its moment comes ──────────────────────────────
-- A rule fires once, when its condition holds and nothing (a conversation or a puzzle) is going on. Rules are
-- checked on entering a scene, at the end of a conversation or a puzzle, and a few times a second.
E.rules = {}
function E.rule(name, when, fire) E.rules[#E.rules + 1] = { name = name, when = when, fire = fire } end

-- Flags that follow from others (tasks done, gates opened); set here so every rule sees them.
E.derivations = {}
function E.derive(f) E.derivations[#E.derivations + 1] = f end

function E.check()
    for _, f in ipairs(E.derivations) do f() end
    if neo.talking() or neo.puzzle.open_now() or neo.reading() then return end
    for _, r in ipairs(E.rules) do
        if not neo.flag["ev." .. r.name] and r.when() then
            neo.flag["ev." .. r.name] = true
            r.fire()
            if neo.talking() or neo.puzzle.open_now() or neo.reading() then return end
        end
    end
end
neo.on("events", E.check)

-- ── scenes: every scene goes through here ───────────────────────────────────
-- Adds what every scene shares: the camera on any place, the timed walk's route, outdoor wind, and the events.
E.after_enter = {}
function E.scene(id, def)
    local function fix(list)
        for _, p in ipairs(list or {}) do
            if p.photo then
                p.use = p.use or {}
                p.use.camera = function(place) p.photo(place) end
            end
            if not p.on_item then
                p.on_item = function(item)
                    if item == "camera" then
                        E.thinks("Nothing here I need a photo of.")
                        return true
                    end
                    return false
                end
            end
        end
    end
    fix(def.places)
    if def.outdoor then def.music = "sounds/wind.wav" end
    local enter = def.on_enter
    def.on_enter = function(d)
        neo.var.whistle = nil
        if not def.outdoor then neo.music(nil) end
        for _, f in ipairs(E.after_enter) do f(id) end
        if enter then enter(d) end
        E.check()
    end
    neo.scene(id, def)
end

-- A conversation: drawn over the scene, and the events checked at its end.
function E.conversation(id, def)
    local done = def.on_end
    def.on_end = function()
        if done then done() end
        E.check()
    end
    if def.sketch == nil then def.sketch = true end
    neo.conversation(id, def)
end

-- ── speaking tubes: once wakes the line, twice rings it ─────────────────────
function E.whistle(tube, ring)
    E.sfx("whistle")
    if neo.var.whistle == tube then
        neo.var.whistle = nil
        ring()
    else
        neo.var.whistle = tube
        if neo.flag.a1_tube_rule then
            E.thinks("Once only wakes the line.")
        else
            E.thinks("Nothing.")
        end
    end
end

-- ── the founder's route marks, drawn in a puzzle ────────────────────────────
E.MARKS = { "bar", "hook-left", "hook-right", "double", "dot", "ring", "cross" }
E.MARK_NAMES = {
    bar = "a bar (straight on)", ["hook-left"] = "a hook to the left", ["hook-right"] = "a hook to the right",
    double = "two bars (hands)", dot = "a dot (rest)", ring = "a ring (water)", cross = "a cross (danger)",
}
function E.draw_mark(d, kind, x, y, size, color, ground)
    local k = size / 48
    local function r(a, b, w, h) d.fill(math.floor(x + a * k), math.floor(y + b * k), math.max(1, math.floor(w * k)), math.max(1, math.floor(h * k)), color) end
    if kind == "bar" then
        r(19, 6, 10, 36)
    elseif kind == "hook-left" then
        r(19, 6, 10, 36)
        r(3, 6, 26, 10)
    elseif kind == "hook-right" then
        r(19, 6, 10, 36)
        r(19, 6, 26, 10)
    elseif kind == "double" then
        r(10, 6, 8, 36)
        r(30, 6, 8, 36)
    elseif kind == "dot" then
        d.circle(x + 24 * k, y + 24 * k, 9 * k, color, true)
    elseif kind == "ring" then
        d.circle(x + 24 * k, y + 24 * k, 13 * k, color, true)
        d.circle(x + 24 * k, y + 24 * k, 7 * k, ground or { 214, 182, 100 }, true)
    elseif kind == "cross" then
        d.line(x + 10 * k, y + 10 * k, x + 38 * k, y + 38 * k, color, math.max(2, math.floor(8 * k)))
        d.line(x + 38 * k, y + 10 * k, x + 10 * k, y + 38 * k, color, math.max(2, math.floor(8 * k)))
    end
end
