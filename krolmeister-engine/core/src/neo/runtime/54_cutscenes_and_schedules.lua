-- Part of the Krolmeister Project (2019-2026).
-- ── cutscenes, and where people are by the clock ────────────────────────────────
-- A cutscene is a timeline of tracks played over the scene (or over a stage of its own): pictures, shapes and text
-- that move along paths with easing, the scene's layers and click places changed, captions and voice lines, sounds
-- and music with fades, a camera over a stage larger than the screen, fades to a color, flags and steps fired at a
-- time, and waits for a click. The manifest's `cutscenes` (by id) and neo.cutscene(id, def) define them; the format
-- is docs/spec/neo-package-format.md, "Cutscenes". Times are in milliseconds from the cutscene's start.
--
-- A schedule says where a character (or anything) is by the game clock: slots of days and times, each with a scene
-- (and a facing and a click place), a pose, the conversation a click starts and what they are doing. A click place
-- with `who` is live only while its one is there. The manifest's `schedules` and neo.schedule(who, def) define them;
-- the manifest's `waiting` says when the player may wait or sleep (neo.wait, neo.sleep). The format is
-- neo-package-format.md, "Schedules".
do
local CUT_CHANNEL = 20      -- the first channel a cutscene's sound tracks play on (one each, eight in turn)

-- ── easing and paths (the editor's js/cutscenes.js computes the same) ────────────
local function clamp01(k) if k < 0 then return 0 elseif k > 1 then return 1 end return k end
local function bounce_out(k)
    local n, d = 7.5625, 2.75
    if k < 1 / d then return n * k * k
    elseif k < 2 / d then k = k - 1.5 / d return n * k * k + 0.75
    elseif k < 2.5 / d then k = k - 2.25 / d return n * k * k + 0.9375 end
    k = k - 2.625 / d
    return n * k * k + 0.984375
end
-- A cubic Bezier easing through (0, 0), (x1, y1), (x2, y2), (1, 1): y where x is k.
local function bezier(c, k)
    local x1, y1, x2, y2 = tonumber(c[1]) or 0, tonumber(c[2]) or 0, tonumber(c[3]) or 1, tonumber(c[4]) or 1
    local function at(a, b, s) return 3 * a * (1 - s) * (1 - s) * s + 3 * b * (1 - s) * s * s + s * s * s end
    local lo, hi = 0, 1
    for _ = 1, 30 do
        local mid = (lo + hi) / 2
        if at(x1, x2, mid) < k then lo = mid else hi = mid end
    end
    return at(y1, y2, (lo + hi) / 2)
end
R.EASINGS = { "linear", "in", "out", "in_out", "smooth", "back", "bounce", "cut" }
function R.ease(name, k)
    k = clamp01(k)
    if type(name) == "table" then return bezier(name, k) end
    if name == nil or name == "linear" then return k end
    if name == "in" then return k * k * k end
    if name == "out" then local u = 1 - k return 1 - u * u * u end
    if name == "in_out" then
        if k < 0.5 then return 4 * k * k * k end
        local u = -2 * k + 2
        return 1 - u * u * u / 2
    end
    if name == "smooth" then return k * k * (3 - 2 * k) end
    if name == "back" then
        local c1 = 1.70158
        local u = k - 1
        return 1 + (c1 + 1) * u * u * u + c1 * u * u
    end
    if name == "bounce" then return bounce_out(k) end
    if name == "cut" then return k >= 1 and 1 or 0 end
    return k
end

-- A point along a path from (x0, y0) through the points `via` ({x1, y1, x2, y2, ...}) to (x1, y1), at k (0 to 1)
-- of its length: a smooth curve through them (Catmull-Rom), or straight lines between them with smooth = false.
function R.path_point(x0, y0, via, x1, y1, k, smooth)
    local pts = { { x0, y0 } }
    if type(via) == "table" then
        for i = 1, #via - 1, 2 do pts[#pts + 1] = { tonumber(via[i]) or 0, tonumber(via[i + 1]) or 0 } end
    end
    pts[#pts + 1] = { x1, y1 }
    if #pts == 2 then return x0 + (x1 - x0) * k, y0 + (y1 - y0) * k end
    local lens, total = {}, 0
    for i = 1, #pts - 1 do
        local dx, dy = pts[i + 1][1] - pts[i][1], pts[i + 1][2] - pts[i][2]
        lens[i] = math.sqrt(dx * dx + dy * dy)
        total = total + lens[i]
    end
    if total <= 0 then return x1, y1 end
    local d, i = k * total, 1
    while i < #lens and d > lens[i] do d, i = d - lens[i], i + 1 end
    local u = lens[i] > 0 and math.min(1, d / lens[i]) or 1
    local p1, p2 = pts[i], pts[i + 1]
    if smooth == false then return p1[1] + (p2[1] - p1[1]) * u, p1[2] + (p2[2] - p1[2]) * u end
    local p0, p3 = pts[i - 1] or p1, pts[i + 2] or p2
    local u2, u3 = u * u, u * u * u
    local function cr(a, b, c, e)
        return 0.5 * (2 * b + (c - a) * u + (2 * a - 5 * b + 4 * c - e) * u2 + (3 * b - a - 3 * c + e) * u3)
    end
    return cr(p0[1], p1[1], p2[1], p3[1]), cr(p0[2], p1[2], p2[2], p3[2])
end

-- ── a track's values at a time ───────────────────────────────────────────────────
-- A track's keys, in order of time: each sets some of the track's values at its time (`at`), reached from the key
-- before that set the same value by the key's `ease`. Numbers move between keys; words (a picture, a text, a color)
-- change at the key. A key with `path` moves x and y along it from the key before.
R.CUT_NUMBERS = { x = true, y = true, w = true, h = true, scale = true, rotate = true, opacity = true, frame = true,
    zoom = true, volume = true, size = true, yaw = true, pitch = true, fov = true }
-- (What a number is before any key sets it, where the track does not say.)
R.CUT_DEFAULTS = { opacity = 1, scale = 1, rotate = 0, zoom = 1 }

local function keys_of(track)
    local keys = track._sorted
    if keys and track._count == #(track.keys or {}) then return keys end
    keys = {}
    for i, k in ipairs(type(track.keys) == "table" and track.keys or {}) do keys[#keys + 1] = { k = k, i = i } end
    table.sort(keys, function(a, b)
        local ta, tb = tonumber(a.k.at) or 0, tonumber(b.k.at) or 0
        if ta ~= tb then return ta < tb end
        return a.i < b.i
    end)
    local out = {}
    for i, e in ipairs(keys) do out[i] = e.k end
    track._sorted, track._count = out, #(track.keys or {})
    return out
end
R.cut_keys = keys_of

-- The value `name` of a track at time t: from its keys, else `base` (the track's own value).
function R.cut_value(track, name, t, base)
    local keys = keys_of(track)
    local prev, nextk
    for _, k in ipairs(keys) do
        if k[name] ~= nil then
            if (tonumber(k.at) or 0) <= t then prev = k else nextk = k break end
        end
    end
    local v0 = prev and prev[name]
    if v0 == nil then v0 = base end
    if not nextk or not R.CUT_NUMBERS[name] or type(nextk[name]) ~= "number" then return v0 end
    if type(v0) ~= "number" then return v0 end
    local t0 = prev and (tonumber(prev.at) or 0) or 0
    local t1 = tonumber(nextk.at) or 0
    if t1 <= t0 then return nextk[name] end
    local e = R.ease(nextk.ease, (t - t0) / (t1 - t0))
    return v0 + (nextk[name] - v0) * e
end

-- A track's position at t: x and y moved together, along the path of the key they move to.
function R.cut_position(track, t, bx, by)
    local keys = keys_of(track)
    local prev, nextk
    for _, k in ipairs(keys) do
        if k.x ~= nil or k.y ~= nil then
            if (tonumber(k.at) or 0) <= t then prev = k else nextk = k break end
        end
    end
    local function xy(k, fx, fy)
        if not k then return fx, fy end
        return (k.x ~= nil and k.x or fx), (k.y ~= nil and k.y or fy)
    end
    local x0, y0 = bx, by
    -- (The position the key before holds is every earlier key's, each taking what it sets.)
    for _, k in ipairs(keys) do
        if (tonumber(k.at) or 0) > t then break end
        x0, y0 = xy(k, x0, y0)
    end
    if not nextk then return x0, y0 end
    local x1, y1 = xy(nextk, x0, y0)
    local t0 = prev and (tonumber(prev.at) or 0) or 0
    local t1 = tonumber(nextk.at) or 0
    if t1 <= t0 then return x1, y1 end
    local e = R.ease(nextk.ease, (t - t0) / (t1 - t0))
    return R.path_point(x0, y0, nextk.path, x1, y1, e, nextk.smooth)
end

-- ── the definitions ─────────────────────────────────────────────────────────────
-- Those of neo.cutscene, then the manifest's (read as asked for, so that a manifest given again is read anew).
R.D.cutscenes = {}
local function fix_cutscene(def)
    if def._fixed then return def end
    def.tracks = type(def.tracks) == "table" and def.tracks or {}
    for i, tr in ipairs(def.tracks) do
        tr.id = tr.id or (tostring(tr.kind or "track") .. i)
        tr.keys = type(tr.keys) == "table" and tr.keys or {}
    end
    def._fixed = true
    return def
end
function R.cutscene_def(id)
    local d = R.D.cutscenes[id]
    if d then return d end
    local m = R.manifest.cutscenes
    if type(m) == "table" and type(m[id]) == "table" then
        m[id].id = id
        return fix_cutscene(m[id])
    end
    return nil
end
-- Every cutscene's id, in order.
function R.cutscene_ids()
    local seen, out = {}, {}
    for id in pairs(R.D.cutscenes) do seen[id] = true end
    for id in pairs(type(R.manifest.cutscenes) == "table" and R.manifest.cutscenes or {}) do seen[id] = true end
    for id in pairs(seen) do out[#out + 1] = id end
    table.sort(out)
    return out
end

-- A caption's reading time at the normal speed (as part 06 gives it), the length a caption key takes on the timeline
-- unless the key says.
function R.caption_estimate(text) return 900 + 45 * #tostring(text or "") end

-- The events of a cutscene, in order: what happens once at a time (a caption said, a sound, a flag, a step, a layer
-- changed, a wait), each with its time and, for some, a hold: a time the cutscene waits at until it is let go.
local function events_of(def)
    if def._events then return def._events end
    local list = {}
    for ti, tr in ipairs(def.tracks) do
        local kind = tr.kind
        for ki, k in ipairs(keys_of(tr)) do
            local at = tonumber(k.at) or 0
            local e = { at = at, track = tr, key = k, kind = kind, order = ti * 10000 + ki }
            if kind == "caption" then
                local text = k.text or ""
                e.ms = tonumber(k.ms) or R.caption_estimate(text)
                if k.wait ~= false then e.hold = at + e.ms end
                list[#list + 1] = e
            elseif kind == "wait" then
                e.hold = at
                list[#list + 1] = e
            elseif kind == "film" then
                if ki == 1 and (tr.sound or k.sound) then list[#list + 1] = e end
            elseif kind == "sound" or kind == "music" or kind == "flags" or kind == "steps" or kind == "layer" then
                list[#list + 1] = e
            end
        end
    end
    table.sort(list, function(a, b)
        if a.at ~= b.at then return a.at < b.at end
        return a.order < b.order
    end)
    def._events = list
    return list
end
R.cut_events = events_of

-- How long a cutscene is: its `length`, else the end of its last key (a caption's or a fade's own time counted).
function R.cut_length(def)
    if tonumber(def.length) then return tonumber(def.length) end
    local last = 0
    for _, tr in ipairs(def.tracks) do
        for _, k in ipairs(keys_of(tr)) do
            local at = tonumber(k.at) or 0
            local d = tonumber(k.ms) or 0
            if tr.kind == "caption" then d = tonumber(k.ms) or R.caption_estimate(k.text) end
            if tr.kind == "sound" or tr.kind == "music" then d = tonumber(k.fade) or 0 end
            last = math.max(last, at + d)
        end
    end
    return last
end

neo.cutscene = setmetatable({}, {
    __call = function(_, id, def)
        if def == nil then
            return function(d)
                d.id = id
                fix_cutscene(d)
                R.D.cutscenes[id] = d
                return d
            end
        end
        if type(id) ~= "string" or type(def) ~= "table" then error("neo.cutscene needs a name and a table", 2) end
        def.id = id
        fix_cutscene(def)
        R.D.cutscenes[id] = def
        return def
    end,
})

-- ── playing ─────────────────────────────────────────────────────────────────────
R.cut = nil

local function seen_ever()
    if type(R.options.cutscenes_seen) ~= "table" then R.options.cutscenes_seen = {} end
    return R.options.cutscenes_seen
end
function neo.cutscene.seen(id)
    return (S.cutscenes_seen and S.cutscenes_seen[id]) or 0
end
function neo.cutscene.playing()
    if not R.cut then return nil end
    return R.cut.id, math.floor(R.cut.t)
end

-- Whether the player may skip the cutscene playing: its `skip` (true, the default; false; or "seen": once the player
-- has seen it to its end in any game).
function R.cut_skippable(c)
    c = c or R.cut
    if not c then return false end
    local s = c.def.skip
    if s == false then return false end
    if s == "seen" then return (seen_ever()[c.id] or 0) > 0 end
    return true
end

local function run_named(v, ...)
    if type(v) == "function" then return R.run(v, ...) end
    if type(v) == "string" and v ~= "" then return R.handle(v, ...) end
    return nil
end

-- What a condition given as data or Lua says: a function, a handler's name (its answer), `flag` and `not_flag`.
function R.data_condition(t)
    if type(t) ~= "table" then return true end
    local function each(v, f)
        if type(v) == "string" then return f(v) end
        if type(v) == "table" then
            for _, x in ipairs(v) do if not f(x) then return false end end
        end
        return true
    end
    if not each(t.flag, function(n) return S.flags[n] and true or false end) then return false end
    if not each(t.not_flag, function(n) return not S.flags[n] end) then return false end
    if type(t.when) == "function" then
        if not R.run(t.when, t) then return false end
    elseif type(t.when) == "string" and t.when ~= "" then
        local f = R.D.handlers[t.when]
        if f and not R.run(f, t) then return false end
    end
    return true
end

-- An event's effect on the game: what a skip applies too (`quiet`: no sounds, no captions).
local function fire(c, e, quiet)
    local k, tr = e.key, e.track
    if e.kind == "flags" then
        R.set_flags(k.set)
        if type(k.vars) == "table" then for n, v in pairs(k.vars) do S.vars[n] = v end end
    elseif e.kind == "steps" then
        if k.run then run_named(k.run, c.def) end
        if k.handler then run_named(k.handler, c.def) end
    elseif e.kind == "layer" then
        local h = neo.layer(k.layer or tr.layer, k.owner or tr.owner)
        local ms = quiet and 0 or (tonumber(k.ms) or 0)
        local does = k.does or "set"
        if does == "show" then h:show()
        elseif does == "hide" then h:hide()
        elseif does == "fade" then h:fade(tonumber(k.opacity) or 0, ms)
        elseif does == "move" then h:move(tonumber(k.x) or 0, tonumber(k.y) or 0, ms)
        end
        if does == "set" or does == "warp" then
            local t = {}
            for _, n in ipairs({ "visible", "opacity", "x", "y", "warp" }) do if k[n] ~= nil then t[n] = k[n] end end
            h:set(t)
        end
    elseif e.kind == "music" then
        if k.stop or k.music == false or k.music == "" then
            if quiet or not tonumber(k.fade) or tonumber(k.fade) <= 0 then neo.music(nil) else c.ramps.music = { from = c.music_volume or 70, to = 0, at = e.at, ms = tonumber(k.fade), stop = true } end
        else
            local name = k.music or tr.music
            local vol = tonumber(k.volume) or 70
            R.music_now = nil
            if quiet then
                neo.music(name, { volume = vol })
            else
                neo.music(name, { volume = (tonumber(k.fade) or 0) > 0 and 0 or vol })
                if (tonumber(k.fade) or 0) > 0 then c.ramps.music = { from = 0, to = vol, at = e.at, ms = tonumber(k.fade) } end
            end
            c.music_volume = vol
        end
    elseif quiet then
        return
    elseif e.kind == "caption" then
        neo.say(k.who or tr.who or "narrator", k.text or "", { filter = k.filter, line = k.line })
    elseif e.kind == "sound" or e.kind == "film" then
        local ch = c.channels[tr.id]
        if not ch then
            ch = CUT_CHANNEL + (c.next_channel % 8)
            c.next_channel = c.next_channel + 1
            c.channels[tr.id] = ch
        end
        if k.stop then
            if (tonumber(k.fade) or 0) > 0 then
                c.ramps[ch] = { from = c.volumes[ch] or 100, to = 0, at = e.at, ms = tonumber(k.fade), stop = true }
            else
                host.stop(ch)
            end
        elseif k.sound or tr.sound then
            local vol = tonumber(k.volume) or tonumber(tr.volume) or 100
            local fade = tonumber(k.fade) or 0
            host.sound(ch, k.sound or tr.sound, k.loop and 0 or 1, fade > 0 and 0 or vol, tr.sound_kind or "effects")
            c.volumes[ch] = vol
            if fade > 0 then c.ramps[ch] = { from = 0, to = vol, at = e.at, ms = fade } end
            c.sounding[ch] = true
        end
    end
end

-- Begins a cutscene: neo.cutscene.play(id[, { at = ms, after = handler or function }]). With `at`, it begins that far
-- in, what comes before applied as a skip applies it.
function neo.cutscene.play(id, opts)
    local def = R.cutscene_def(id)
    if not def then
        R.log("no cutscene named " .. tostring(id))
        return false
    end
    opts = type(opts) == "table" and opts or {}
    if R.cut then R.cut_finish(R.cut, true) end
    local c = { id = id, def = def, t = 0, fired = 0, released = {}, channels = {}, volumes = {}, ramps = {},
        sounding = {}, next_channel = 0, after = opts.after, start_state = R.serialize(S), wait_left = nil,
        music_before = R.music_now }
    R.cut = c
    S.hand = nil
    R.log("cutscene: " .. id)
    local from = tonumber(opts.at) or 0
    if from > 0 then
        local events = events_of(def)
        while c.fired < #events and events[c.fired + 1].at < from do
            c.fired = c.fired + 1
            local e = events[c.fired]
            fire(c, e, true)
            if e.hold then c.released[c.fired] = true end
        end
        c.t = from
    end
    R.cut_fire_due(c)
    return true
end

-- The cutscene's events up to its time now, fired in turn; one that holds stops the time at its hold.
function R.cut_fire_due(c)
    local events = events_of(c.def)
    while c.fired < #events and events[c.fired + 1].at <= c.t do
        c.fired = c.fired + 1
        fire(c, events[c.fired], false)
        if R.cut ~= c then return end
    end
end

-- The hold the time is stopped at now, if any: the first event fired whose hold is reached and not let go.
local function hold_now(c)
    local events = events_of(c.def)
    for i = 1, c.fired do
        local e = events[i]
        if e.hold and not c.released[i] and e.hold <= c.t then return e, i end
    end
    -- (A caption still to come or showing holds where its key's time ends.)
    return nil
end

local function captions_quiet() return R.caption == nil and #R.captions == 0 end

-- Whether a wait may end by itself after its time: not while the player has asked for no timers or captions held.
local function timed_waits()
    return not neo.option("no_timers") and not neo.option("caption_hold") and R.manifest.captions_wait_for_click ~= true
end

-- The time moved on by ms, stopping at holds: a caption's waits until it has been read, a wait's until a click.
function R.advance_cut(c, ms)
    local events = events_of(c.def)
    local left = ms
    for _ = 1, 64 do
        if R.cut ~= c then return end
        local e, i = hold_now(c)
        if e then
            if e.kind == "caption" then
                if captions_quiet() then c.released[i] = true else return end
            else
                local limit = tonumber(e.key.ms)
                if limit and limit > 0 and timed_waits() then
                    c.wait_left = (c.wait_left or limit) - left
                    left = 0
                    if c.wait_left <= 0 then
                        c.released[i], c.wait_left = true, nil
                    else
                        return
                    end
                else
                    return
                end
            end
        else
            if left <= 0 then return end
            -- (The time goes on to the next hold or event, whichever is first, and no further this step.)
            local stop = c.t + left
            for j = 1, #events do
                local x = events[j]
                if x.hold and not c.released[j] and x.hold > c.t and x.hold < stop then stop = x.hold end
            end
            local step = stop - c.t
            c.t = stop
            left = left - step
            R.cut_fire_due(c)
        end
    end
end

-- The sounds' fades, from the cutscene's time.
local function advance_ramps(c)
    for ch, r in pairs(c.ramps) do
        local k = r.ms > 0 and clamp01((c.t - r.at) / r.ms) or 1
        local v = r.from + (r.to - r.from) * k
        if ch == "music" then host.media_volume(2, v) c.music_volume = v else host.media_volume(ch, v) c.volumes[ch] = v end
        if k >= 1 then
            if r.stop then
                if ch == "music" then neo.music(nil) else host.stop(ch) end
            end
            c.ramps[ch] = nil
        end
    end
end

-- Ends the cutscene playing: `skipped` applies every event not yet fired (each flag and step, a layer's last
-- change, the music's), stops its sounds and captions. Then the cutscene is seen, and what comes after runs.
function R.cut_finish(c, skipped)
    if R.cut ~= c then return end
    local events = events_of(c.def)
    if skipped then
        while c.fired < #events do
            c.fired = c.fired + 1
            fire(c, events[c.fired], true)
        end
        R.captions, R.caption = {}, nil
        host.stop(1)
        for ch in pairs(c.sounding) do host.stop(ch) end
        if c.ramps.music and c.ramps.music.stop then neo.music(nil) end
    else
        for ch in pairs(c.sounding) do
            if c.ramps[ch] and c.ramps[ch].stop then host.stop(ch) end
        end
    end
    -- (Looping sounds stop with the cutscene; the others play out.)
    for _, tr in ipairs(c.def.tracks) do
        if tr.kind == "sound" and c.channels[tr.id] then
            for _, k in ipairs(keys_of(tr)) do if k.loop then host.stop(c.channels[tr.id]) break end end
        end
    end
    if c.music_volume then host.media_volume(2, c.music_volume) end
    -- (A view track leaves the view at its last key, played out or skipped.)
    R.cut_apply_views(c, R.cut_length(c.def) + 1)
    -- (Places whose look the cutscene keeps.)
    for _, tr in ipairs(c.def.tracks) do
        if tr.kind == "place" and tr.keep then
            S.place_looks = S.place_looks or {}
            S.place_looks[R.cut_place_key(tr)] = R.cut_place_look(tr, R.cut_length(c.def) + 1)
        end
    end
    if c.def.music_after == "scene" then
        local def = R.scene_def()
        R.music_now = nil
        neo.music(def and def.music or nil)
    end
    R.cut = nil
    S.cutscenes_seen = S.cutscenes_seen or {}
    S.cutscenes_seen[c.id] = (S.cutscenes_seen[c.id] or 0) + 1
    if not skipped then
        local seen = seen_ever()
        seen[c.id] = (seen[c.id] or 0) + 1
        host.save_write("options", R.serialize(R.options))
    end
    R.log((skipped and "cutscene skipped: " or "cutscene ended: ") .. c.id)
    run_named(c.def["then"])
    run_named(c.after)
end

function neo.cutscene.skip()
    if R.cut then R.cut_finish(R.cut, true) end
end
-- Ends the cutscene playing where it is, applying nothing more (for a game's own way out of one).
function neo.cutscene.stop()
    local c = R.cut
    if not c then return end
    for ch in pairs(c.sounding) do host.stop(ch) end
    R.captions, R.caption = {}, nil
    host.stop(1)
    R.cut = nil
    R.log("cutscene stopped: " .. c.id)
end

-- A click: a caption shown is passed, a wait is let go.
function R.cut_click(c)
    if R.caption then
        R.skip_caption()
        return
    end
    local e, i = hold_now(c)
    if e and e.kind == "wait" then
        c.released[i], c.wait_left = true, nil
    end
end

-- ── what a cutscene shows at a time ─────────────────────────────────────────────
-- The stage: the scene's part (over the scene), or the cutscene's `stage` size, or its backdrop's size. The camera
-- shows part of it: its middle (x, y) and `zoom` (1: the stage fills the scene's part; more: nearer).
function R.cut_stage(def)
    local a = R.area
    if type(def.stage) == "table" and tonumber(def.stage[1]) and tonumber(def.stage[2]) then return tonumber(def.stage[1]), tonumber(def.stage[2]) end
    if def.backdrop and not R.sketch_only() then
        local w, h = R.picture_size(def.backdrop)
        if w then return w, h end
    end
    return a.w, a.h
end

function R.cut_camera(def, t)
    local sw, sh = R.cut_stage(def)
    local a = R.area
    local cam
    for _, tr in ipairs(def.tracks) do if tr.kind == "camera" then cam = tr break end end
    local cx, cy, zoom = sw / 2, sh / 2, 1
    if cam then
        cx, cy = R.cut_position(cam, t, tonumber(cam.x) or cx, tonumber(cam.y) or cy)
        zoom = R.cut_value(cam, "zoom", t, tonumber(cam.zoom) or 1)
    end
    local fit = math.max(a.w / sw, a.h / sh)
    local s = fit * math.max(0.05, zoom)
    return { cx = cx, cy = cy, s = s }
end

-- A panorama's view by a cutscene's "view" tracks (part 56): yaw and pitch in degrees, and its field of view (`fov`, or
-- `zoom`: the panorama's own field of view divided by it). Before its first key a track holds the view as it was.
-- Gives { yaw, pitch, fov } at t, or nil before the first key or with no view track. `base` is the view to begin from.
function R.cut_view(tr, t, base, own_fov)
    local keys = keys_of(tr)
    if #keys == 0 or t < (tonumber(keys[1].at) or 0) then return nil end
    local yaw = R.cut_value(tr, "yaw", t, base.yaw)
    local pitch = R.cut_value(tr, "pitch", t, base.pitch)
    local fov = R.cut_value(tr, "fov", t, nil)
    local zoom = R.cut_value(tr, "zoom", t, nil)
    -- (The later of fov and zoom given at or before t decides.)
    local fat, zat = -1, -1
    for _, k in ipairs(keys) do
        local at = tonumber(k.at) or 0
        if at <= t then
            if k.fov ~= nil then fat = at end
            if k.zoom ~= nil then zat = at end
        end
    end
    if zoom and (not fov or zat > fat) then fov = (own_fov or 75) / math.max(0.05, zoom) end
    return { yaw = yaw, pitch = pitch, fov = fov or base.fov }
end

-- The view tracks applied to the scene's panorama at t (a turn at once: neo.look with ms 0).
function R.cut_apply_views(c, t)
    if not neo.look or not neo.view then return end
    for _, tr in ipairs(c.def.tracks) do
        if tr.kind == "view" then
            local def = R.scene_def()
            local pd = def and R.pano and R.pano.def(def)
            if pd then
                if not c.view0 then
                    local y, p, f = neo.view()
                    c.view0 = { yaw = y or 0, pitch = p or 0, fov = f or tonumber(pd.fov) or 75 }
                end
                local v = R.cut_view(tr, t, c.view0, tonumber(pd.fov) or 75)
                if v then neo.look(v.yaw, v.pitch, { ms = 0, fov = v.fov }) end
            end
        end
    end
end

-- A stage point on the screen.
local function to_screen(cam, x, y)
    local a = R.area
    return a.x + a.w / 2 + (x - cam.cx) * cam.s, a.y + a.h / 2 + (y - cam.cy) * cam.s
end

-- An element's values at t: its track's own, moved by its keys. Nil before its first key, or once hidden.
function R.cut_element(tr, t)
    local keys = keys_of(tr)
    local first = keys[1] and (tonumber(keys[1].at) or 0) or 0
    if t < first then return nil end
    local e = { kind = tr.kind }
    e.x, e.y = R.cut_position(tr, t, tonumber(tr.x) or 0, tonumber(tr.y) or 0)
    for _, n in ipairs({ "w", "h", "scale", "rotate", "opacity", "frame", "size" }) do
        local base = tonumber(tr[n])
        if base == nil then base = R.CUT_DEFAULTS[n] end
        e[n] = R.cut_value(tr, n, t, base)
    end
    for _, n in ipairs({ "picture", "text", "color", "shape", "label", "flip", "visible", "blend" }) do e[n] = R.cut_value(tr, n, t, tr[n]) end
    if e.visible == false then return nil end
    e.opacity = e.opacity or 1
    e.scale = e.scale or 1
    return e
end

-- The local time of a sprite element: from its track's first key (a film plays from where it begins).
local function element_ms(tr, t)
    local keys = keys_of(tr)
    return t - (keys[1] and (tonumber(keys[1].at) or 0) or 0)
end

local function draw_element(tr, e, cam, t)
    local w, h = e.w, e.h
    if (not w or not h) and e.picture then
        local pw, ph = R.picture_size(e.picture)
        w, h = w or pw or 100, h or ph or 100
    end
    w, h = w or 100, h or 100
    local sw, sh = w * e.scale, h * e.scale
    local x, y = e.x + (w - sw) / 2, e.y + (h - sh) / 2
    local op = math.floor(clamp01(e.opacity) * 255 + 0.5)
    if op <= 0 then return end
    if tr.kind == "text" then
        local sx, sy = to_screen(cam, x, y)
        local size = (e.size or 32) * e.scale * cam.s
        R.text(e.text or "", sx, sy, sw * cam.s, sh * cam.s, size, R.color(e.color or "white", op), tr.align or 0, tr.valign or 0, tr.bold ~= false, true)
        return
    end
    local pic = e.picture
    if (tr.kind == "picture" or tr.kind == "film") and pic and not R.sketch_only() then
        local sp = R.sprites[pic]
        local file, part = pic, nil
        if sp then
            file = sp.picture
            local frame = e.frame and math.floor(e.frame) or { ms = element_ms(tr, t) }
            part = R.sprite_part(sp, frame)
        else
            local pw, ph = host.picture_size(pic)
            if pw then part = { 0, 0, pw, ph } end
        end
        if part then
            local q = R.warp_corners(x, y, sw, sh, { rotate = e.rotate, flip = e.flip }) or { x, y, x + sw, y, x + sw, y + sh, x, y + sh }
            for i = 1, 8, 2 do q[i], q[i + 1] = to_screen(cam, q[i], q[i + 1]) end
            host.picture_quad(file, part[1], part[2], part[3], part[4], q, op, e.blend or "normal")
            return
        end
    end
    -- (A shape, or a picture that is missing or not drawn: the sketch of its kind.)
    local sx, sy = to_screen(cam, x, y)
    if op < 255 then host.layer_begin() end
    R.sketch.shape(e.shape or "box", sx, sy, sw * cam.s, sh * cam.s, e.color or "stone", e.label, false)
    if op < 255 then host.layer_end(op, "normal", 0, 0) end
end

-- The places a cutscene moves or changes in the scene ("place" tracks: `place`, an id in the scene now, or
-- "scene/place"), each by dx, dy, frame, opacity, picture and hidden.
function R.cut_place_key(tr)
    local id = tostring(tr.place or tr.target or "")
    if id:find("/", 1, true) then return id end
    return tostring(tr.scene or S.scene) .. "/" .. id
end

-- A place track's look at t: moved by x and y (from where the place is), its frame, opacity, picture, hidden.
function R.cut_place_look(tr, t)
    local keys = keys_of(tr)
    local first = keys[1] and (tonumber(keys[1].at) or 0) or 0
    if t < first then return {} end
    local look = { frame = R.cut_value(tr, "frame", t, nil), opacity = R.cut_value(tr, "opacity", t, nil),
        picture = R.cut_value(tr, "picture", t, nil), hidden = R.cut_value(tr, "hidden", t, nil) }
    local x, y = R.cut_position(tr, t, 0, 0)
    if x ~= 0 or y ~= 0 then look.dx, look.dy = x, y end
    return look
end

-- A place's look kept in the game's state (as a place track with keep = true leaves it): neo.place_look(scene, id)
-- gives { dx, dy, frame, opacity, picture, hidden } or nil; with a table, sets it; with false, puts the place back.
function neo.place_look(scene, id, look)
    local key = tostring(scene) .. "/" .. tostring(id)
    S.place_looks = S.place_looks or {}
    if look == nil then return R.copy(S.place_looks[key]) end
    S.place_looks[key] = look ~= false and R.copy(look) or nil
    return S.place_looks[key]
end

-- Every place definition of a scene by id (its own, its facings', its layers').
local function scene_places(def)
    local out = {}
    local function add(list)
        for _, p in ipairs(type(list) == "table" and list or {}) do if p.id then out[p.id] = out[p.id] or p end end
    end
    local function layers(list)
        for _, L in ipairs(type(list) == "table" and list or {}) do
            add(L.places)
            layers(L.layers)
        end
    end
    add(def.places)
    for _, f in ipairs(type(def.facings) == "table" and def.facings or {}) do
        add(f.places)
        layers(f.layers)
    end
    layers(def.layers)
    return out
end
R.scene_places = scene_places

-- Changes laid over places while a frame is drawn and clicked, and put back after it: a cutscene's place tracks,
-- the looks cutscenes keep, and the schedules (live only where their one is; the slot's pose, conversation, look).
local function place_overrides(c)
    local def = R.scene_def()
    if not def then return nil end
    local places = scene_places(def)
    local undo = {}
    local function change(p, field, v)
        undo[#undo + 1] = { p, field, p[field] }
        p[field] = v
    end
    local function apply_look(p, look)
        if look.dx or look.dy then
            local dx, dy = look.dx or 0, look.dy or 0
            if p.rect then change(p, "rect", { p.rect[1] + dx, p.rect[2] + dy, p.rect[3], p.rect[4] }) end
            if p.poly then
                local pts = {}
                for i = 1, #p.poly, 2 do pts[i], pts[i + 1] = p.poly[i] + dx, p.poly[i + 1] + dy end
                change(p, "poly", pts)
            end
        end
        if look.frame then change(p, "frame", math.floor(look.frame)) end
        if look.picture then change(p, "picture", look.picture) end
        if look.opacity and look.opacity < 1 then
            local w = {}
            for k, v in pairs(type(p.warp) == "table" and p.warp or {}) do w[k] = v end
            w.alpha = look.opacity
            change(p, "warp", w)
        end
        if look.hidden then change(p, "when", function() return false end) end
    end
    for key, look in pairs(S.place_looks or {}) do
        local sid, pid = key:match("^(.-)/(.*)$")
        if sid == S.scene and places[pid] then apply_look(places[pid], look) end
    end
    for _, p in pairs(places) do
        if p.who and R.schedule_of(p.who) then
            local slot, scene, facing = R.slot_now(p.who)
            local here = slot and scene == S.scene and (not facing or facing == "" or facing == S.facing) and
                (not slot.spot or slot.spot == "" or slot.spot == p.id)
            if not here then
                change(p, "when", function() return false end)
            else
                if slot.pose then change(p, "picture", slot.pose) end
                if slot.frame then change(p, "frame", slot.frame) end
                if slot.talk then change(p, "talk", slot.talk) change(p, "on_click", nil) end
                if slot.look then change(p, "look", slot.look) end
            end
        end
    end
    if c then
        for _, tr in ipairs(c.def.tracks) do
            if tr.kind == "place" then
                local sid, pid = R.cut_place_key(tr):match("^(.-)/(.*)$")
                if sid == S.scene and places[pid] then
                    apply_look(places[pid], R.cut_place_look(tr, c.t))
                end
            end
        end
    end
    return undo
end
local function put_back(undo)
    for i = #(undo or {}), 1, -1 do
        local u = undo[i]
        u[1][u[2]] = u[3]
    end
end
R.place_overrides, R.put_back_places = place_overrides, put_back

-- Draws a cutscene at its time now: what is under it (the scene, a color or its backdrop), its elements, a fade, the
-- letterbox bars, and the caption over them.
function R.draw_cut(c)
    local def, t, a = c.def, c.t, R.area
    local cam = R.cut_camera(def, t)
    local T = R.theme
    host.clip(a.x, a.y, a.w, a.h)
    local under = def.under or "scene"
    if under == "scene" and not def.backdrop then
        local sw, sh = R.cut_stage(def)
        local plain = math.abs(cam.s - math.max(a.w / sw, a.h / sh)) < 1e-6 and math.abs(cam.cx - sw / 2) < 1e-6 and math.abs(cam.cy - sh / 2) < 1e-6
        if plain then
            R.draw_scene()
        else
            -- (The scene drawn, then the camera's part of it laid over the scene's part.)
            host.layer_begin()
            R.draw_scene()
            local vw, vh = a.w / cam.s, a.h / cam.s
            local ax, ay = a.x + cam.cx - vw / 2, a.y + cam.cy - vh / 2
            host.layer_end(255, "normal", 0, 0, { a.x, a.y, a.x + a.w, a.y, a.x + a.w, a.y + a.h, a.x, a.y + a.h }, ax, ay, vw, vh)
        end
        R.targets = {}
    else
        R.fill(a.x, a.y, a.w, a.h, def.color or "black")
        if def.backdrop and not R.sketch_only() then
            local sw, sh = R.cut_stage(def)
            local pw, ph = R.picture_size(def.backdrop)
            if pw then
                local q = { 0, 0, sw, 0, sw, sh, 0, sh }
                for i = 1, 8, 2 do q[i], q[i + 1] = to_screen(cam, q[i], q[i + 1]) end
                local sp = R.sprites[def.backdrop]
                local file, part = def.backdrop, { 0, 0, pw, ph }
                if sp then file, part = sp.picture, R.sprite_part(sp, { ms = t }) end
                host.picture_quad(file, part[1], part[2], part[3], part[4], q, 255, "normal")
            end
        elseif def.backdrop then
            R.sketch.backdrop(a, def.color or "slate")
        end
    end
    for _, tr in ipairs(def.tracks) do
        if tr.kind == "picture" or tr.kind == "shape" or tr.kind == "text" or tr.kind == "film" then
            local e = R.cut_element(tr, t)
            if e then
                if tr.kind == "film" then
                    e.picture = e.picture or tr.film
                    if not e.w then
                        local sw, sh = R.cut_stage(def)
                        e.w, e.h = sw, sh
                    end
                end
                draw_element(tr, e, cam, t)
            end
        end
    end
    for _, tr in ipairs(def.tracks) do
        if tr.kind == "fade" then
            local op = R.cut_value(tr, "opacity", t, tonumber(tr.opacity) or 0) or 0
            if op > 0 then R.fill(a.x, a.y, a.w, a.h, R.color(R.cut_value(tr, "color", t, tr.color) or "black", math.floor(clamp01(op) * 255 + 0.5))) end
        end
    end
    local bars = tonumber(def.bars) or 0
    if bars > 0 then
        local len = R.cut_length(def)
        local k = clamp01(math.min(t / 400, (len - t) / 400))
        local bh = math.floor(bars * R.ease("smooth", k) + 0.5)
        if bh > 0 then
            R.fill(a.x, a.y, a.w, bh, "black")
            R.fill(a.x, a.y + a.h - bh, a.w, bh, "black")
        end
    end
    R.draw_caption()
    local e = hold_now(c)
    if e and e.kind == "wait" and not R.caption then
        local s = 28
        R.ui.icon("play", a.x + a.w - s - 24, a.y + a.h - s - 20, s, T.veil_text)
        if e.key.text then
            local w = math.min(a.w - 80, 520)
            R.ui.veil(a.x + math.floor((a.w - w) / 2), a.y + a.h - 70, w, 44)
            R.text(e.key.text, a.x + math.floor((a.w - w) / 2), a.y + a.h - 70, w, 44, T.text_body, T.veil_text, 0, 0, false, true)
        end
    end
    host.clip()
end

-- A frame while a cutscene plays: its time moved on (unless a panel is open), it drawn, and the click and keys taken:
-- a click passes a caption or lets a wait go, Space or Enter the same, Escape opens the menu (a game saved now
-- resumes at the cutscene's start, or after it), and the Skip button ends it.
function R.cut_frame(input, c)
    local ms = input.ms or 0
    local a = R.area
    if not R.panel then
        R.advance_captions(ms)
        R.advance_layers(ms)
        R.advance_cut(c, ms)
        if R.cut ~= c then return false end
        advance_ramps(c)
        R.cut_apply_views(c, c.t)
        if c.fired >= #events_of(c.def) and c.t >= R.cut_length(c.def) and not hold_now(c) then
            R.cut_finish(c, false)
            R.apply_pending()
            return false
        end
    end
    R.targets, R.focus_list = {}, {}
    R.layer_moves = {}
    local undo = place_overrides(c)
    R.draw_cut(c)
    put_back(undo)
    R.targets = {}
    local b, T = R.bar, R.theme
    if c.def.bar == true then
        R.draw_bar()
        R.targets = {}
    elseif not b.over then
        R.fill(b.x, b.y, b.w, b.h, T.ground)
    end
    if not R.panel then
        local e = hold_now(c)
        if R.caption or (e and e.kind == "wait") then
            R.target({ key = "caption", x = a.x, y = a.y, w = a.w, h = a.h, pointer = "arrow", act = function() R.cut_click(c) end })
        else
            R.target({ key = "cutscene", x = a.x, y = a.y, w = a.w, h = a.h, pointer = "arrow", act = function() end })
        end
        if R.cut_skippable(c) then
            local bw, bh = 96, 32
            local bx = b.over and (a.x + a.w - bw - 16) or (b.x + b.w - bw - 16)
            local by = b.over and (a.y + 16) or (b.y + math.floor((b.h - bh) / 2))
            R.panel_button("cutscene:skip", bx, by, bw, bh, R.say_text("skip"), function() R.cut_finish(c, true) end)
        end
    else
        if R.panel == "journal" then R.panel = nil else R.draw_menu() end
    end
    local over = R.target_at(input.x, input.y)
    R.hovered_key = over and over.key or nil
    if input.pointer and input.x >= 0 then R.draw_pointer((over and over.pointer) or "arrow", input.x, input.y) end
    if input.released then
        local t = R.target_at(input.x, input.y)
        if t and t.act then R.run(t.act) end
    elseif input.right_released then
        if R.panel then R.panel = nil elseif R.cut == c then R.cut_click(c) end
    end
    local taken = R.focus_keys(input)
    for _, key in ipairs(input.keys or {}) do
        if taken[key] then
        elseif key == 27 then
            if R.panel then R.panel = nil else R.panel = "menu" end
        elseif (key == 32 or key == 13) and not R.panel and R.cut == c then
            R.cut_click(c)
        end
    end
    R.apply_pending()
    return true
end

-- What a cutscene shows at a time, as data (for tools, and the editor's preview): { camera = { x, y, zoom, scale },
-- elements = { { id, kind, x, y, w, h, scale, rotate, opacity, frame, picture, text, color, shape }, ... },
-- places = { { id, dx, dy, frame, opacity, picture, hidden }, ... }, fades = { { id, color, opacity }, ... } }.
function neo.cutscene.state(id, t)
    local def = R.cutscene_def(id)
    if not def then return nil end
    t = tonumber(t) or 0
    local cam = R.cut_camera(def, t)
    local sw, sh = R.cut_stage(def)
    local fit = math.max(R.area.w / sw, R.area.h / sh)
    local out = { camera = { x = cam.cx, y = cam.cy, zoom = cam.s / fit, scale = cam.s }, elements = {}, places = {}, fades = {}, views = {} }
    local sdef = R.scene_def()
    local pd = sdef and R.pano and R.pano.def(sdef)
    for _, tr in ipairs(def.tracks) do
        if tr.kind == "picture" or tr.kind == "shape" or tr.kind == "text" or tr.kind == "film" then
            local e = R.cut_element(tr, t)
            if e then
                e.id = tr.id
                out.elements[#out.elements + 1] = e
            end
        elseif tr.kind == "place" then
            local look = R.cut_place_look(tr, t)
            look.id = tr.id
            out.places[#out.places + 1] = look
        elseif tr.kind == "view" then
            local base = { yaw = 0, pitch = 0, fov = pd and tonumber(pd.fov) or 75 }
            if neo.view then
                local y, p, f = neo.view()
                if y then base = { yaw = y, pitch = p, fov = f } end
            end
            local v = R.cut_view(tr, t, base, pd and tonumber(pd.fov) or 75)
            if v then v.id = tr.id out.views[#out.views + 1] = v end
        elseif tr.kind == "fade" then
            out.fades[#out.fades + 1] = { id = tr.id, color = R.cut_value(tr, "color", t, tr.color) or "black",
                opacity = R.cut_value(tr, "opacity", t, tonumber(tr.opacity) or 0) or 0 }
        end
    end
    return out
end

-- ── starting on entering a scene ─────────────────────────────────────────────────
-- A cutscene with `enter` (a scene's id, or a list) plays as the player enters that scene: once (`once`, the default),
-- or each time (once = false), while its condition (`when`, `flag`, `not_flag`) holds.
function R.cut_on_enter(scene)
    if R.cut then return end
    for _, id in ipairs(R.cutscene_ids()) do
        local def = R.cutscene_def(id)
        local enter = def.enter
        local hit = enter == scene
        if type(enter) == "table" then for _, s in ipairs(enter) do hit = hit or s == scene end end
        if hit and not (def.once ~= false and neo.cutscene.seen(id) > 0) and R.data_condition(def) then
            neo.cutscene.play(id)
            return
        end
    end
end

-- ── schedules: where people are by the clock ─────────────────────────────────────
-- schedules = { who = { slots = { { days, from, to (or period), every, lasts, offset (rounds), scene, facing, spot,
-- pose, frame, talk, look, doing, when, flag, not_flag }, ... }, away = { scene, ... } (where they are when no slot holds; none: nowhere) } }. A slot
-- with days holds before one for every day; among the same, the first listed. A list alone is the slots.
R.D.schedules = {}
local function fix_schedule(def)
    if type(def) ~= "table" then return { slots = {} } end
    if def.slots == nil and def[1] ~= nil then def = { slots = def } end
    def.slots = type(def.slots) == "table" and def.slots or {}
    return def
end
function neo.schedule(who, def) R.D.schedules[who] = fix_schedule(def) end
-- Someone's schedule: neo.schedule's, else the manifest's.
function R.schedule_of(who)
    local d = R.D.schedules[who]
    if d then return d end
    local m = R.manifest.schedules
    if type(m) == "table" and type(m[who]) == "table" then
        if m[who].slots == nil then m[who] = fix_schedule(m[who]) end
        return m[who]
    end
    return nil
end
-- Everyone with a schedule, in order.
function R.scheduled()
    local seen, out = {}, {}
    for who in pairs(R.D.schedules) do seen[who] = true end
    for who in pairs(type(R.manifest.schedules) == "table" and R.manifest.schedules or {}) do seen[who] = true end
    for who in pairs(seen) do out[#out + 1] = who end
    table.sort(out)
    return out
end

-- The parts of the day a period's name takes, as [from, to) minutes (the manifest's clock periods, else the stock).
function R.period_ranges(name)
    local periods = (R.manifest.clock and R.manifest.clock.periods) or
        { { "night", "00:00" }, { "morning", "06:00" }, { "afternoon", "12:00" }, { "evening", "18:00" }, { "night", "22:00" } }
    local out = {}
    for i, p in ipairs(periods) do
        if p[1] == name then
            local from = R.minutes_of(p[2])
            local to = periods[i + 1] and R.minutes_of(periods[i + 1][2]) or 1440
            out[#out + 1] = { from, to }
        end
    end
    return out
end

local function on_day(slot, day)
    local d = slot.days
    if d == nil or d == "" then return true end
    if type(d) == "number" then return d == day end
    if type(d) == "table" then
        for _, x in ipairs(d) do if x == day then return true end end
        return false
    end
    return tonumber(d) == day
end

-- Whether a slot holds at a day and minute (its condition aside).
function R.slot_at(slot, day, minute)
    if slot.period then
        for _, r in ipairs(R.period_ranges(slot.period)) do
            if minute >= r[1] and minute < r[2] then return on_day(slot, day) end
        end
        return false
    end
    local a = slot.from and R.minutes_of(slot.from) or 0
    local b = slot.to and R.minutes_of(slot.to) or 1440
    if b == 0 then b = 1440 end
    -- (Rounds: within the slot's times, only `lasts` minutes of every `every`, from `offset` minutes into each.)
    local every = tonumber(slot.every)
    if every and every > 0 then
        local into = ((minute - a) % 1440) % every
        local from = tonumber(slot.offset) or 0
        if into < from or into >= from + (tonumber(slot.lasts) or every) then return false end
    end
    if a <= b then return on_day(slot, day) and minute >= a and minute < b end
    -- (A slot past midnight: its evening on its day, its small hours on the next.)
    if minute >= a then return on_day(slot, day) end
    if minute < b then return on_day(slot, day - 1) end
    return false
end

-- The slot that holds for `who` at a day and minute (the clock's now if not given), and its scene and facing.
function R.slot_now(who, day, minute)
    local def = R.schedule_of(who)
    if not def then return nil end
    -- (The clock read through neo.clock, so that what watches the game's questions sees that a schedule asked.)
    if not day or not minute then
        local d, m = neo.clock.now()
        day, minute = day or d, minute or m
    end
    local best, rank
    for i, slot in ipairs(def.slots) do
        if R.slot_at(slot, day, minute) and R.data_condition(slot) then
            local r = (slot.days ~= nil and slot.days ~= "") and 0 or 1
            if not best or r < rank then best, rank = slot, r end
        end
        if best and rank == 0 then break end
    end
    best = best or def.away
    if not best then return nil end
    return best, best.scene, best.facing
end

-- Where someone is: their scene and facing now (or at a day and "HH:MM"), and their slot.
function neo.where(who, day, time)
    local slot, scene, facing = R.slot_now(who, day, time and R.minutes_of(time) or nil)
    return scene, facing, slot
end
-- Whether someone is in the scene now (or the scene named).
function neo.here(who, scene)
    local _, at = R.slot_now(who)
    return at ~= nil and at == (scene or S.scene)
end
-- What someone is doing now: their slot's `doing`.
function neo.doing(who)
    local slot = R.slot_now(who)
    return slot and slot.doing or nil
end
-- Everyone (with a schedule) in a scene now.
function neo.present(scene)
    scene = scene or S.scene
    local out = {}
    for _, who in ipairs(R.scheduled()) do
        local _, at = R.slot_now(who)
        if at == scene then out[#out + 1] = who end
    end
    return out
end

-- The next minute from now (to two days on) at which someone's slot changes (only those of the scene named, or of
-- anyone); nil if none does.
function R.next_change(scene)
    local day, minute = S.clock.day, S.clock.minute
    local whos = R.scheduled()
    local function sig(d, m)
        local parts = {}
        for _, who in ipairs(whos) do
            local slot, at = R.slot_now(who, d, m)
            if not scene or at == scene then parts[#parts + 1] = who .. "=" .. tostring(slot) end
        end
        return table.concat(parts, ",")
    end
    local now = sig(day, minute)
    for step = 1, 2880 do
        local m = minute + step
        local d = day + math.floor(m / 1440)
        m = m % 1440
        if sig(d, m) ~= now then return step end
    end
    return nil
end

-- ── waiting and sleeping ──────────────────────────────────────────────────────────
-- The manifest's `waiting`: { choices = { { label, minutes | until ("HH:MM", a period's name, "next" or "next_here")
-- } }, menu (a Wait entry in the menu), scenes (where; none: anywhere), not_when (flags that forbid it), countdown
-- (true: allowed while a countdown runs), refuse (words when it is not allowed), say (words as time passes),
-- sleep = { scenes, from, to (when sleep is allowed), wake ("HH:MM"), refuse, say } }.
function R.waiting() return type(R.manifest.waiting) == "table" and R.manifest.waiting or (R.waiting_rules or {}) end
function neo.waiting(rules) R.waiting_rules = type(rules) == "table" and rules or nil end

local function listed(list, v)
    if list == nil then return true end
    if type(list) == "string" then return list == v end
    for _, x in ipairs(list) do if x == v then return true end end
    return false
end

-- Whether the player may wait (or sleep) now; with false, the words why.
function R.may_wait(sleeping)
    local w = R.waiting()
    local rules = sleeping and (type(w.sleep) == "table" and w.sleep or nil) or w
    if not rules then return false, nil end
    if R.cut or R.talk or R.puzzle then return false, nil end
    if S.countdown and not rules.countdown then return false, rules.refuse or w.refuse end
    if not listed(rules.scenes, S.scene) then return false, rules.refuse or w.refuse end
    local forbid = rules.not_when or w.not_when
    if type(forbid) == "string" then forbid = { forbid } end
    for _, f in ipairs(type(forbid) == "table" and forbid or {}) do
        if S.flags[f] then return false, rules.refuse or w.refuse end
    end
    if sleeping and (rules.from or rules.to) then
        if not neo.clock.between(rules.from or "00:00", rules.to or "24:00") then return false, rules.too_early or rules.refuse end
    end
    return true
end

-- Minutes from now to a time ("HH:MM", a period's name, "next": someone's slot changes, "next_here": someone's in
-- this scene).
function R.minutes_until(target)
    if target == "next" then return R.next_change(nil) end
    if target == "next_here" then return R.next_change(S.scene) end
    local at
    local ranges = R.period_ranges(target)
    if #ranges > 0 then
        local best
        for _, r in ipairs(ranges) do
            local d = (r[1] - S.clock.minute) % 1440
            if d > 0 and (not best or d < best) then best = d end
        end
        return best
    end
    at = R.minutes_of(target)
    local d = (at - S.clock.minute) % 1440
    if d == 0 then d = 1440 end
    return d
end

-- neo.wait(minutes | "HH:MM" | period | "next" | "next_here"[, { force = true }]): the clock moved on, as waiting moves it;
-- gives the minutes waited, or false and why not.
function neo.wait(how, opts)
    local force = type(opts) == "table" and opts.force
    if not force then
        local ok, why = R.may_wait(false)
        if not ok then
            if why then neo.say("player", why) end
            return false, why
        end
    end
    local minutes = type(how) == "number" and how or R.minutes_until(how)
    if not minutes or minutes <= 0 then return false end
    neo.clock.advance(minutes)
    R.log("waited: " .. minutes .. " minutes, " .. neo.clock.time())
    local w = R.waiting()
    if w.say and not force then neo.say("narrator", w.say) end
    return minutes
end

-- neo.sleep([{ force = true }]): to the sleep's wake time (the next morning), if sleep is allowed now.
function neo.sleep(opts)
    local w = R.waiting()
    local rules = type(w.sleep) == "table" and w.sleep or {}
    local force = type(opts) == "table" and opts.force
    if not force then
        local ok, why = R.may_wait(true)
        if not ok then
            if why then neo.say("player", why) end
            return false, why
        end
    end
    local d = (R.minutes_of(rules.wake or "07:00") - S.clock.minute) % 1440
    if d == 0 then d = 1440 end
    neo.clock.advance(d)
    R.log("slept: to day " .. S.clock.day .. ", " .. neo.clock.time())
    if rules.say then neo.say("narrator", rules.say) end
    if rules.on_wake then run_named(rules.on_wake) end
    return d
end

-- The waiting panel: the choices, each a button, and Back.
function neo.open_waiting()
    local ok, why = R.may_wait(false)
    if not ok then
        if why then neo.say("player", why) end
        return false
    end
    R.overlay = "waiting"
    return true
end
local function wait_choices()
    local w = R.waiting()
    if type(w.choices) == "table" and #w.choices > 0 then return w.choices end
    local out = { { minutes = 60 }, { ["until"] = "next_here" } }
    if type(w.sleep) == "table" then out[#out + 1] = { sleep = true } end
    return out
end
local function choice_label(ch)
    if ch.label then return ch.label end
    if ch.sleep then return R.say_text("sleep") end
    if ch["until"] == "next" or ch["until"] == "next_here" then return R.say_text("wait_next") end
    if ch.minutes then return string.format(R.say_text("wait_for"), math.floor(ch.minutes / 60), ch.minutes % 60) end
    return R.say_text("wait_until") .. " " .. tostring(ch["until"])
end
function R.draw_waiting()
    local T = R.theme
    R.blocker("waiting")
    R.fill(0, 0, R.W, R.H, T.scrim)
    local list = wait_choices()
    local w, rowH = 360, 40
    local h = (#list + 1) * (rowH + 8) + 56
    local x, y = math.floor((R.W - w) / 2), math.floor((R.H - h) / 2)
    R.ui.panel(x, y, w, h, R.say_text("wait"))
    R.text(neo.clock.text(), x, y + 34, w, 18, T.text_small, T.muted, 0, -1, false, false)
    for i, ch in ipairs(list) do
        R.panel_button("wait:" .. i, x + 20, y + 56 + (i - 1) * (rowH + 8), w - 40, rowH, choice_label(ch), function()
            if R.overlay == "waiting" then R.overlay = nil end
            if ch.sleep then neo.sleep() else neo.wait(ch.minutes or ch["until"]) end
        end)
    end
    R.panel_button("wait:back", x + 20, y + 56 + #list * (rowH + 8), w - 40, rowH, R.say_text("back"), function() if R.overlay == "waiting" then R.overlay = nil end end)
end

R.default_texts.wait = R.default_texts.wait or "Wait"
R.default_texts.wait_next = R.default_texts.wait_next or "Until something changes"
R.default_texts.wait_for = R.default_texts.wait_for or "Wait %d:%02d"
R.default_texts.wait_until = R.default_texts.wait_until or "Until"
R.default_texts.sleep = R.default_texts.sleep or "Sleep"

if R.menu_extras then
    table.insert(R.menu_extras, function()
        local w = R.waiting()
        if not w.menu then return nil end
        local ok = R.may_wait(false)
        return { "menu:wait", R.say_text("wait"), function()
            R.panel = nil
            R.overlay = "waiting"
        end, not ok }
    end)
end

-- A click place may wait or sleep: `wait = true` opens the waiting panel, `sleep = true` sleeps.
do
    local base_click = R.click_place
    function R.click_place(p)
        if not S.hand and p.sleep and not p.on_click then return neo.sleep() end
        if not S.hand and p.wait and not p.on_click then return neo.open_waiting() end
        return base_click(p)
    end
    local base_pointer = R.place_pointer
    function R.place_pointer(p)
        if not S.hand and not p.pointer and (p.sleep or p.wait) and not p.on_click then return "use" end
        return base_pointer(p)
    end
end

-- A frame while the waiting panel is up: the game still beneath, the panel alone taking the input.
local function waiting_frame(input, frame)
    frame({ ms = 0, x = -1, y = -1, keys = {}, typed = "", held = input.held, repeats = input.repeats, pointer = false })
    R.input = input
    R.targets, R.focus_list = {}, {}
    R.draw_waiting()
    local over = R.target_at(input.x, input.y)
    R.hovered_key = over and over.key or nil
    if input.pointer and input.x >= 0 then R.draw_pointer((over and over.pointer) or "arrow", input.x, input.y) end
    if input.released then
        local t = R.target_at(input.x, input.y)
        if t and t.act then R.run(t.act) end
    elseif input.right_released then
        if R.overlay == "waiting" then R.overlay = nil end
    end
    local taken = R.focus_keys(input)
    for _, key in ipairs(input.keys or {}) do
        if not taken[key] and key == 27 then if R.overlay == "waiting" then R.overlay = nil end end
    end
    R.apply_pending()
end

-- ── joined to the rest of the runtime ─────────────────────────────────────────────
do
    local base_busy = neo.busy
    function neo.busy() return base_busy() or R.cut ~= nil end

    local base_enter = R.enter
    function R.enter(scene, facing)
        base_enter(scene, facing)
        if S.scene == scene then R.cut_on_enter(scene) end
    end

    -- (A game saved during a cutscene keeps the state as it began, and says so: loaded, it plays the cutscene from
    -- its start, or, with the cutscene's `resume = "after"`, applies it as a skip does.)
    local base_save = neo.save
    function neo.save(slot)
        local c = R.cut
        if not c then return base_save(slot) end
        local now = S
        local start = R.unserialize(c.start_state)
        if type(start) ~= "table" then return base_save(slot) end
        start.cutscene_resume = { id = c.id, mode = c.def.resume == "after" and "after" or "start" }
        start.playtime = now.playtime
        S = start
        local ok = base_save(slot)
        S = now
        return ok
    end

    local base_restore = R.restore
    function R.restore(state)
        if R.cut then
            for ch in pairs(R.cut.sounding) do host.stop(ch) end
            R.cut = nil
        end
        if R.overlay == "waiting" then R.overlay = nil end
        local ok = base_restore(state)
        if ok and type(S.cutscene_resume) == "table" then
            local r = S.cutscene_resume
            S.cutscene_resume = nil
            if R.cutscene_def(r.id) then
                neo.cutscene.play(r.id)
                if r.mode == "after" and R.cut then R.cut_finish(R.cut, true) end
            end
        end
        return ok
    end

    local base_new = R.new_game
    function R.new_game()
        if R.cut then
            for ch in pairs(R.cut.sounding) do host.stop(ch) end
            R.cut = nil
        end
        if R.overlay == "waiting" then R.overlay = nil end
        return base_new()
    end

    local base_lose, base_win = neo.lose, neo.win
    function neo.lose(text)
        if R.cut then R.cut = nil end
        return base_lose(text)
    end
    function neo.win(text)
        if R.cut then R.cut = nil end
        return base_win(text)
    end

    local frame = neo_frame
    function neo_frame(input)
        if R.cut and not R.choosing and not R.ending then
            R.input = input
            if R.cut_frame(input, R.cut) then return end
            -- (The cutscene ended before this frame was drawn: the game's frame draws it, no more time passing.)
            local copy = {}
            for k, v in pairs(input) do copy[k] = v end
            copy.ms = 0
            input = copy
        end
        if R.overlay == "waiting" and not R.choosing then return waiting_frame(input, frame) end
        local undo = place_overrides(nil)
        frame(input)
        put_back(undo)
    end
end
end
