-- Part of the Krolmeister Project (2019-2026).
-- ── the kit: media parts (a film or sound played, paused, wound) ─────────────
-- The structure kind `media`: a recording (a film, a sound, or both) with its controls, its time the screen part's
-- value. Times are in milliseconds.
--   { kind = "media", id (the screen part's id, and the first word of the others'; default "media"),
--     x, y, w, h (the screen), film (a sprite or a picture), frames (pictures in turn: names, or { picture, ms }),
--     frame_ms, sound, length_ms (else the sound's, else the frames'), start_ms, autoplay, loop, speed,
--     wind_speed, wind_sound ("mute" | "fast"), step_ms, volume, channel, sound_kind, screen_does ("toggle" | "none"),
--     controls (a list of what each button does, or { does, id, hold, x, y, w, h, ... }), scrub (a bar), bar_h,
--     show_time, cues = { { at, id } }, captions = { { from, to, text } },
--     bands = { { id, sound, volume, rate, loop, channel, volume_from, rate_from, tune = { from, name, at, width },
--                 allowed, ... } } }
-- The screen part holds the values value (the time), mode ("play", "pause", "wind", "rewind", "scrub"), frame,
-- volume (0 to 100) and speed (the play speed: 1 its own). Each band part holds volume, rate (a percentage of its
-- own speed) and heard (what is heard of it, 0 to 100). Setting any of these from elsewhere moves the recording.
-- Events: `media` on the screen part ({ does, at }) for each control used, `press` on a control, `cue` on the screen
-- part ({ cue, at }) as playing or winding forward passes a cue, `ended` as it reaches its end.
do
local K = R.kit

local function num(v, d) return type(v) == "number" and v or d end
local function round(v) return math.floor(v + 0.5) end

local DOES = { "play", "pause", "toggle", "stop", "rewind", "wind", "back", "forward", "start", "end" }
local MODES = { "play", "pause", "wind", "rewind", "scrub" }
local MODE_OK = {}
for _, m in ipairs(MODES) do MODE_OK[m] = true end

-- The sounds a puzzle's recordings have on channels now, so that a closed puzzle's are stopped.
local sounding = {}

local function stop_channel(ch)
    if sounding[ch] then
        host.stop(ch)
        sounding[ch] = nil
    end
end

local function stop_all_of(p)
    for ch, owner in pairs(sounding) do
        if owner == p then stop_channel(ch) end
    end
end

local function stop_strays()
    for ch, owner in pairs(sounding) do
        if owner ~= R.puzzle then stop_channel(ch) end
    end
end

-- ── a recording's state ─────────────────────────────────────────────────────
local function base_id(spec) return spec.id or spec.prefix or "media" end

local function frames_of(spec)
    local list = {}
    for _, f in ipairs(type(spec.frames) == "table" and spec.frames or {}) do
        if type(f) == "string" then list[#list + 1] = { picture = f }
        elseif type(f) == "table" then list[#list + 1] = { picture = f.picture or f[1], ms = f.ms } end
    end
    return list
end

local function frame_ms(spec)
    local sp = type(spec.film) == "string" and R.sprites[spec.film]
    return math.max(1, num(spec.frame_ms, sp and sp.ms or 100))
end

local function film_length(spec, frames)
    local per = frame_ms(spec)
    if #frames > 0 then
        local t = 0
        for _, f in ipairs(frames) do t = t + math.max(1, num(f.ms, per)) end
        return t
    end
    local sp = type(spec.film) == "string" and R.sprites[spec.film]
    if sp then return math.max(1, num(sp.frames, 1)) * per end
    return 0
end

local function sound_length(name)
    if type(name) ~= "string" or not host.media_length then return nil end
    return host.media_length(name)
end

local function length_of(spec, frames)
    if type(spec.length_ms) == "number" then return math.max(0, spec.length_ms) end
    local s = sound_length(spec.sound)
    if s then return round(s) end
    return film_length(spec, frames)
end

local function band_list(spec, id)
    local out = {}
    for i, b in ipairs(type(spec.bands) == "table" and spec.bands or {}) do
        if type(b) == "table" then
            out[#out + 1] = { def = b, id = b.id or (id .. ":band:" .. i), channel = num(b.channel, num(spec.channel, 9) - i) }
        end
    end
    return out
end

local function control_list(spec, id)
    local list = spec.controls
    if list == nil then list = { "rewind", "play", "pause", "wind" } end
    local out = {}
    for _, c in ipairs(type(list) == "table" and list or {}) do
        local t = type(c) == "table" and c or { does = c }
        if type(t.does) == "string" then
            local own = {}
            for k, v in pairs(t) do own[k] = v end
            own.id = t.id or (id .. ":" .. t.does)
            out[#out + 1] = own
        end
    end
    return out
end

local function S(p, spec)
    p.kit.media = p.kit.media or {}
    local st = p.kit.media[spec]
    if st then return st end
    local id = base_id(spec)
    local frames = frames_of(spec)
    st = { id = id, spec = spec, frames = frames, length = length_of(spec, frames), mode = "pause", t = 0, speed = 1,
        volume = num(spec.volume, 100), written = {}, bands = band_list(spec, id), controls = control_list(spec, id),
        channel = num(spec.channel, 9), sound = nil, held = nil, before = nil }
    st.t = math.max(0, math.min(st.length, num(spec.start_ms, 0)))
    st.speed = num(spec.speed, 1)
    if spec.autoplay then st.mode = "play" end
    for _, b in ipairs(st.bands) do
        b.volume, b.rate, b.heard, b.sound = num(b.def.volume, 100), num(b.def.rate, 100), 0, nil
    end
    p.kit.media[spec] = st
    return st
end

local function find(p, id)
    for _, st in pairs(p.kit and p.kit.media or {}) do
        if st.id == id then return st end
    end
end

-- The frame shown at a time: its number (from 1) and its picture.
local function frame_at(st, t)
    local spec = st.spec
    local per = frame_ms(spec)
    if #st.frames > 0 then
        local at = 0
        for i, f in ipairs(st.frames) do
            at = at + math.max(1, num(f.ms, per))
            if t < at then return i, f.picture end
        end
        return #st.frames, st.frames[#st.frames].picture
    end
    if type(spec.film) == "string" then
        local sp = R.sprites[spec.film]
        if sp then
            local n = math.max(1, num(sp.frames, 1))
            return math.max(1, math.min(n, math.floor(t / per) + 1)), spec.film
        end
        return 1, spec.film
    end
    return 1, nil
end

local function rate_of(st)
    if st.mode == "play" then return st.speed end
    if st.mode == "wind" then return num(st.spec.wind_speed, 4) end
    if st.mode == "rewind" then return -num(st.spec.wind_speed, 4) end
    return 0
end

-- ── moving the recording ────────────────────────────────────────────────────
local function seek(st, t)
    st.t = math.max(0, math.min(st.length, num(t, 0)))
    st.jumped = true
end

local function set_mode(st, mode)
    if not MODE_OK[mode] then return end
    st.mode = mode
end

local function act(p, st, does)
    local step = num(st.spec.step_ms, 1000)
    if does == "play" then
        if st.t >= st.length and st.length > 0 and not st.spec.loop then seek(st, 0) end
        set_mode(st, "play")
    elseif does == "pause" then set_mode(st, "pause")
    elseif does == "toggle" then
        if st.mode == "pause" then act(p, st, "play") else set_mode(st, "pause") end
        return
    elseif does == "stop" then set_mode(st, "pause") seek(st, 0)
    elseif does == "rewind" then set_mode(st, st.mode == "rewind" and "pause" or "rewind")
    elseif does == "wind" then set_mode(st, st.mode == "wind" and "pause" or "wind")
    elseif does == "back" then seek(st, st.t - step)
    elseif does == "forward" then seek(st, st.t + step)
    elseif does == "start" then seek(st, 0)
    elseif does == "end" then seek(st, st.length)
    end
end

local function used(p, st, does, control)
    if control then K.emit(p, "press", control, { does = does }) end
    K.emit(p, "media", st.id, { does = does, at = round(st.t) })
end

-- ── sound ───────────────────────────────────────────────────────────────────
local function tune_share(p, tune)
    if type(tune) ~= "table" or not tune.from then return 1 end
    local f = tonumber(K.get(p, tune.from, tune.name))
    if not f then return 0 end
    local width = num(tune.width, 1)
    if width <= 0 then return f == num(tune.at, 0) and 1 or 0 end
    return math.max(0, 1 - math.abs(f - num(tune.at, 0)) / width)
end

-- A channel made to play `name` from time t, at a rate and loudness: started, moved, set or stopped as needed. A
-- sound played once that reached its end is not begun again until the recording is moved or stopped.
local function follow(p, ch, name, want, t, rate, volume, loops, kind, slot, jumped)
    if not want or not name then
        if slot.sound then stop_channel(ch) slot.sound = nil end
        slot.done = nil
        return
    end
    if jumped then slot.done = nil end
    local s = slot.sound
    if s and not host.playing(ch) then
        sounding[ch], slot.sound, s = nil, nil, nil
        if not jumped then slot.done = true end
    end
    volume = round(volume)
    if not s then
        if slot.done or (t > 50 and not host.media_seek) then return end
        if host.sound(ch, name, loops, volume, kind) then
            sounding[ch] = p
            if host.media_seek and t > 0 then host.media_seek(ch, t) end
            if host.media_rate and rate ~= 1 then host.media_rate(ch, rate) end
            slot.sound = { rate = rate, volume = volume }
        end
        return
    end
    if host.media_seek then
        local drift = loops ~= 0 and host.media_position and math.abs(num(host.media_position(ch), t) - t) or 0
        if jumped or drift > 150 * math.max(1, math.abs(rate)) then host.media_seek(ch, t) end
    end
    if host.media_rate and s.rate ~= rate then
        host.media_rate(ch, rate)
        s.rate = rate
    end
    if host.media_volume and s.volume ~= volume then
        host.media_volume(ch, volume)
        s.volume = volume
    end
end

local function sounds(p, st)
    local spec = st.spec
    local rate = rate_of(st)
    local heard = st.mode == "play" or (st.mode == "wind" and spec.wind_sound == "fast")
    local kind = spec.sound_kind or "effects"
    if spec.sound then
        st.main = st.main or {}
        follow(p, st.channel, spec.sound, heard and st.t < st.length, st.t, rate, st.volume, 1, kind, st.main, st.jumped)
    end
    for _, b in ipairs(st.bands) do
        local d = b.def
        b.heard = round(st.volume * math.max(0, math.min(100, b.volume)) / 100 * tune_share(p, d.tune))
        if d.loop == false then
            follow(p, b.channel, d.sound, heard and b.heard > 0 and st.t < st.length, st.t, rate * b.rate / 100, b.heard, 1,
                kind, b, st.jumped)
        else
            -- (A looped band keeps its own time: it is not moved with the recording.)
            follow(p, b.channel, d.sound, heard and b.heard > 0, 0, rate * b.rate / 100, b.heard, 0, kind, b, false)
        end
    end
end

-- ── each frame ──────────────────────────────────────────────────────────────
-- (Each value written is kept, so that one set from elsewhere since is seen and the recording follows it.)
local function write(p, id, st, name, v)
    st.written[id .. "|" .. name] = v
    K.set(p, id, name, v)
end

local function changed_elsewhere(p, id, st, name)
    local v = K.get(p, id, name)
    if v ~= nil and v ~= st.written[id .. "|" .. name] then return v end
    return nil
end

local function read_values(p, st)
    local v = changed_elsewhere(p, st.id, st, "value")
    if v ~= nil and tonumber(v) then seek(st, tonumber(v)) end
    v = changed_elsewhere(p, st.id, st, "mode")
    if v ~= nil then set_mode(st, v) end
    v = changed_elsewhere(p, st.id, st, "volume")
    if v ~= nil and tonumber(v) then st.volume = tonumber(v) end
    v = changed_elsewhere(p, st.id, st, "speed")
    if v ~= nil and tonumber(v) then st.speed = tonumber(v) end
    for _, b in ipairs(st.bands) do
        v = changed_elsewhere(p, b.id, st, "volume")
        if v ~= nil and tonumber(v) then b.volume = tonumber(v) end
        v = changed_elsewhere(p, b.id, st, "rate")
        if v ~= nil and tonumber(v) then b.rate = tonumber(v) end
        local d = b.def
        if d.volume_from then
            local f = tonumber(K.get(p, d.volume_from, d.volume_name))
            if f then b.volume = f end
        end
        if d.rate_from then
            local f = tonumber(K.get(p, d.rate_from, d.rate_name))
            if f then b.rate = f end
        end
    end
end

local function write_values(p, st)
    write(p, st.id, st, "value", round(st.t))
    write(p, st.id, st, "mode", st.mode)
    write(p, st.id, st, "frame", (frame_at(st, st.t)))
    write(p, st.id, st, "volume", st.volume)
    write(p, st.id, st, "speed", st.speed)
    for _, b in ipairs(st.bands) do
        write(p, b.id, st, "volume", b.volume)
        write(p, b.id, st, "rate", b.rate)
        write(p, b.id, st, "heard", b.heard)
    end
end

local function held(p, id)
    local ptr = p.pointer or {}
    return (ptr.down or ptr.pressed) and p.held_key == "puzzle:" .. id
end

-- The time a point across the bar stands for.
local function time_at_bar(p, st, x)
    local bar = p.by_id and p.by_id[st.id .. ":bar"]
    if not bar or bar.w <= 0 then return nil end
    local share = math.max(0, math.min(1, (x - bar.x) / bar.w))
    local t = share * st.length
    local snap = num(st.spec.snap_ms, 0)
    if snap > 0 then t = round(t / snap) * snap end
    return t
end

local function hands(p, st)
    for _, c in ipairs(st.controls) do
        if c.hold then
            if held(p, c.id) then
                if st.held ~= c.id then
                    if not st.held then st.before = st.mode end
                    st.held = c.id
                    act(p, st, c.does)
                    if c.does == "rewind" or c.does == "wind" then set_mode(st, c.does) end
                    used(p, st, c.does, c.id)
                end
            elseif st.held == c.id then
                st.held = nil
                set_mode(st, st.before or "pause")
            end
        end
    end
    if st.spec.scrub ~= false then
        local bid = st.id .. ":bar"
        if held(p, bid) then
            if st.held ~= bid then
                st.before = st.held and st.before or st.mode
                st.held = bid
                set_mode(st, "scrub")
            end
            local t = time_at_bar(p, st, (p.pointer or {}).x or 0)
            if t and t ~= st.t then seek(st, t) end
        elseif st.held == bid then
            st.held = nil
            set_mode(st, st.before or "pause")
            used(p, st, "scrub", nil)
        end
    end
end

local function advance(p, st, ms)
    local rate = rate_of(st)
    if rate == 0 or st.length <= 0 then return end
    local from = st.t
    local to = from + ms * rate
    local ended = false
    if to >= st.length then
        if st.spec.loop and rate > 0 then
            to = to % st.length
            st.jumped = true
        else
            to = st.length
            ended = rate > 0
        end
    elseif to <= 0 then
        to = 0
    end
    st.t = to
    if rate > 0 then
        local hi = to < from and st.length or to
        for i, c in ipairs(type(st.spec.cues) == "table" and st.spec.cues or {}) do
            local at = num(c.at, -1)
            if (at > from and at <= hi) or (to < from and at >= 0 and at <= to) then
                K.emit(p, "cue", st.id, { cue = c.id or i, at = at })
            end
        end
    end
    if ended or (to <= 0 and rate < 0) then
        if st.held then st.before = "pause" else set_mode(st, "pause") end
        if ended then K.emit(p, "ended", st.id, { at = round(st.length) }) end
    end
end

local function tick(p, ms, spec)
    stop_strays()
    local st = S(p, spec)
    read_values(p, st)
    hands(p, st)
    advance(p, st, ms)
    sounds(p, st)
    st.jumped = false
    write_values(p, st)
end

-- ── the parts ───────────────────────────────────────────────────────────────
local KEEP_OUT = { id = true, does = true, hold = true }

local function boxes(spec, st)
    local a = R.area
    local w, h = num(spec.w, 640), num(spec.h, 360)
    local x, y = num(spec.x, round((a.w - w) / 2)), num(spec.y, 80)
    local bar_h = num(spec.bar_h, 14)
    local out = { screen = { x, y, w, h } }
    local below = y + h + 8
    if spec.scrub ~= false then
        out.bar = { x, below, w, bar_h }
        below = below + bar_h + 10
    end
    local bw, bh, gap = num(spec.button_w, 56), num(spec.button_h, 40), 10
    local n = #st.controls
    local cx = x + round((w - (n * bw + (n - 1) * gap)) / 2)
    for i = 1, n do out[i] = { cx + (i - 1) * (bw + gap), below, bw, bh } end
    below = below + bh + 12
    local nb = #st.bands
    local bandw, bandh = 28, 90
    local bx = x + round((w - (nb * bandw + (nb - 1) * gap)) / 2)
    out.bands = {}
    for i = 1, nb do out.bands[i] = { bx + (i - 1) * (bandw + gap), below, bandw, bandh } end
    return out
end

local function at_box(t, b) t.x, t.y, t.w, t.h = b[1], b[2], b[3], b[4] end

local function build(p, spec)
    local st = S(p, spec)
    local bx = boxes(spec, st)
    local out = {}
    local screen = { id = st.id, look_kind = "media", media = st, color = spec.color or "night",
        value = round(st.t), values = { mode = st.mode, frame = (frame_at(st, st.t)), volume = st.volume, speed = st.speed } }
    at_box(screen, bx.screen)
    for _, k in ipairs({ "picture", "looks", "layer", "label", "takes", "allowed", "groups" }) do screen[k] = spec[k] end
    if (spec.screen_does or "toggle") == "toggle" then
        screen.act = function(pp)
            act(pp, st, "toggle")
            used(pp, st, "toggle", nil)
        end
    end
    out[#out + 1] = screen
    if spec.scrub ~= false then
        local bar = { id = st.id .. ":bar", look_kind = "media_bar", media = st, color = spec.bar_color,
            act = function(pp)
                local t = time_at_bar(pp, st, (pp.pointer or {}).x or 0)
                if t then seek(st, t) end
            end }
        at_box(bar, bx.bar)
        out[#out + 1] = bar
    end
    for i, c in ipairs(st.controls) do
        local t = {}
        for k, v in pairs(c) do if not KEEP_OUT[k] then t[k] = v end end
        t.id = c.id
        t.look_kind = t.look_kind or "media_button"
        t.does, t.media = c.does, st
        at_box(t, { num(c.x, bx[i][1]), num(c.y, bx[i][2]), num(c.w, bx[i][3]), num(c.h, bx[i][4]) })
        local does, id, hold = c.does, c.id, c.hold
        t.act = function(pp)
            if hold then return end
            act(pp, st, does)
            used(pp, st, does, id)
        end
        out[#out + 1] = t
    end
    for i, b in ipairs(st.bands) do
        local t = {}
        for k, v in pairs(b.def) do
            if not ({ sound = true, volume = true, rate = true, loop = true, channel = true, tune = true,
                volume_from = true, rate_from = true, volume_name = true, rate_name = true })[k] then t[k] = v end
        end
        t.id = b.id
        t.look_kind = t.look_kind or "media_band"
        t.band, t.media = b, st
        t.color = t.color or "teal"
        t.values = { volume = b.volume, rate = b.rate, heard = b.heard }
        local d = b.def
        at_box(t, { num(d.x, bx.bands[i][1]), num(d.y, bx.bands[i][2]), num(d.w, bx.bands[i][3]), num(d.h, bx.bands[i][4]) })
        out[#out + 1] = t
    end
    return out
end

local function reset(p, spec)
    local st = p.kit.media and p.kit.media[spec]
    if not st then return end
    if st.main and st.main.sound then stop_channel(st.channel) end
    for _, b in ipairs(st.bands) do if b.sound then stop_channel(b.channel) end end
    p.kit.media[spec] = nil
end

-- ── what other parts of the kit and the maker's own parts may ask ───────────
K.media = {}

-- Does what a control does ("play", "pause", "toggle", "stop", "rewind", "wind", "back", "forward", "start", "end").
function K.media.control(p, id, does)
    local st = find(p, id)
    if not st then return end
    act(p, st, does)
    used(p, st, does, nil)
end

function K.media.seek(p, id, ms)
    local st = find(p, id)
    if st then seek(st, ms) end
end

function K.media.time(p, id)
    local st = find(p, id)
    return st and round(st.t)
end

function K.media.length(p, id)
    local st = find(p, id)
    return st and st.length
end

-- ── looks ───────────────────────────────────────────────────────────────────
local function clock_text(ms)
    ms = math.max(0, math.floor(ms or 0))
    local s = math.floor(ms / 1000)
    return string.format("%d:%02d.%d", math.floor(s / 60), s % 60, math.floor(ms % 1000 / 100))
end

-- Text in the middle of a box given in the scene's points.
local function text(s, x, y, w, h, size, color, bold)
    local sx, sy = R.scene_point(x, y)
    R.text(s, sx, sy, w, h, size, color, 0, 0, bold, false)
end

K.register("look", "media", {
    draw = function(p, part, look, on, x, y, w, h)
        local st = part.media
        if not st then return end
        local _, pic = frame_at(st, st.t)
        local drawn = false
        if pic and not R.sketch_only() then
            local n = frame_at(st, st.t)
            drawn = neo.draw.picture(pic, x, y, w, h, { frame = R.sprites[pic] and n or nil })
        end
        if not drawn then
            neo.draw.fill(x, y, w, h, look.color or "night")
            neo.draw.frame(x, y, w, h, (on.hover or on.pressed) and R.theme.mark or R.theme.control_line, R.theme.line_thick)
            if look.label and look.label ~= "" then
                text(tostring(look.label), x, y, w, h / 2, look.size or R.theme.text_title, look.text_color or R.theme.scene_text, true)
            end
        end
        for _, c in ipairs(type(st.spec.captions) == "table" and st.spec.captions or {}) do
            if type(c) == "table" and st.t >= num(c.from, 0) and st.t < num(c.to, math.huge) and c.text then
                neo.draw.fill(x, y + h - 44, w, 40, R.theme.veil)
                text(tostring(c.text), x + 8, y + h - 44, w - 16, 40, R.theme.text_body, R.theme.veil_text, false)
            end
        end
        if st.spec.show_time ~= false then
            neo.draw.text(clock_text(st.t), x + w - 110, y + 6, 104, 22, R.theme.text_body, R.theme.scene_title, 1, true)
        end
    end,
})

K.register("look", "media_bar", {
    draw = function(p, part, look, on, x, y, w, h)
        local st = part.media
        if not st then return end
        neo.draw.fill(x, y, w, h, look.color or R.theme.raised)
        local share = st.length > 0 and st.t / st.length or 0
        neo.draw.fill(x, y, round(w * share), h, look.fill or R.theme.accent)
        if st.spec.show_cues then
            for _, c in ipairs(type(st.spec.cues) == "table" and st.spec.cues or {}) do
                local cx = x + round(w * num(c.at, 0) / math.max(1, st.length))
                neo.draw.line(cx, y, cx, y + h, R.theme.text, R.theme.line_thin)
            end
        end
        local kx = x + round(w * share)
        neo.draw.fill(kx - 4, y - 3, 8, h + 6, (on.hover or on.pressed) and R.theme.mark or R.theme.text)
    end,
})

-- (Each control drawn as its mark: triangles for play and winding, bars for pause, a square for stop.)
local function tri(cx, cy, s, dir, color)
    neo.draw.poly({ cx - dir * s / 2, cy - s / 2, cx + dir * s / 2, cy, cx - dir * s / 2, cy + s / 2 }, color, true)
end

K.register("look", "media_button", {
    draw = function(p, part, look, on, x, y, w, h)
        local st = part.media
        local active = st and ((part.does == "play" and st.mode == "play") or (part.does == "pause" and st.mode == "pause")
            or (part.does == "wind" and st.mode == "wind") or (part.does == "rewind" and st.mode == "rewind"))
        local face, edge, ink, width = R.kit.face(look, { hover = on.hover, pressed = on.pressed, selected = active })
        neo.draw.fill(x, y, w, h, face)
        neo.draw.frame(x, y, w, h, edge, width)
        if look.label and look.label ~= "" then
            text(tostring(look.label), x, y, w, h, look.size or R.theme.text_body, ink, true)
            return
        end
        local cx, cy, s = x + w / 2, y + h / 2, math.min(w, h) * 0.45
        local does = part.does
        if does == "toggle" then does = (st and st.mode ~= "pause") and "pause" or "play" end
        if does == "play" then tri(cx, cy, s, 1, ink)
        elseif does == "pause" then
            neo.draw.fill(cx - s / 2, cy - s / 2, s / 3, s, ink)
            neo.draw.fill(cx + s / 6, cy - s / 2, s / 3, s, ink)
        elseif does == "stop" then neo.draw.fill(cx - s / 2, cy - s / 2, s, s, ink)
        elseif does == "wind" then tri(cx - s / 4, cy, s / 2 * 1.4, 1, ink) tri(cx + s / 4, cy, s / 2 * 1.4, 1, ink)
        elseif does == "rewind" then tri(cx - s / 4, cy, s / 2 * 1.4, -1, ink) tri(cx + s / 4, cy, s / 2 * 1.4, -1, ink)
        elseif does == "forward" or does == "end" then
            tri(cx - s / 6, cy, s * 0.8, 1, ink)
            neo.draw.fill(cx + s / 3, cy - s / 2, s / 6, s, ink)
        elseif does == "back" or does == "start" then
            tri(cx + s / 6, cy, s * 0.8, -1, ink)
            neo.draw.fill(cx - s / 3 - s / 6, cy - s / 2, s / 6, s, ink)
        end
    end,
})

K.register("look", "media_band", {
    draw = function(p, part, look, on, x, y, w, h)
        local b = part.band
        neo.draw.fill(x, y, w, h, R.theme.surface)
        local share = b and math.max(0, math.min(100, b.heard)) / 100 or 0
        local fh = round(h * share)
        neo.draw.fill(x, y + h - fh, w, fh, look.color or R.theme.accent)
        neo.draw.frame(x, y, w, h, (on.hover or on.pressed) and R.theme.mark or R.theme.control_line, R.theme.line_thick)
        if look.label and look.label ~= "" then
            neo.draw.text(tostring(look.label), x - 20, y + h + 2, w + 40, 18, R.theme.text_small, look.text_color or R.theme.scene_text, 0, false)
        end
    end,
})

-- ── the kind's options ──────────────────────────────────────────────────────
local CONTROL_SCHEMA = {
    { id = "does", type = "choice", choices = DOES, default = "play" },
    { id = "id", type = "text" },
    { id = "hold", type = "bool", default = false, label = "Acts only while held" },
    { id = "x", type = "number" }, { id = "y", type = "number" }, { id = "w", type = "number" }, { id = "h", type = "number" },
    { id = "label", type = "text" }, { id = "color", type = "text" }, { id = "picture", type = "picture" },
}
local BAND_SCHEMA = {
    { id = "id", type = "text" },
    { id = "sound", type = "sound" },
    { id = "volume", type = "number", default = 100, min = 0, max = 100 },
    { id = "rate", type = "number", default = 100, min = 1, label = "Speed (percent of its own)" },
    { id = "loop", type = "bool", default = true, label = "Loops (else follows the recording's time)" },
    { id = "channel", type = "int", min = 3, max = 9 },
    { id = "volume_from", type = "part", label = "Volume from a part's value" },
    { id = "volume_name", type = "text", label = "That value's name" },
    { id = "rate_from", type = "part", label = "Speed from a part's value" },
    { id = "rate_name", type = "text", label = "That value's name" },
    { id = "tune", type = "list", label = "Heard near a frequency: { from, name, at, width }" },
    { id = "allowed", type = "list" },
    { id = "x", type = "number" }, { id = "y", type = "number" }, { id = "w", type = "number" }, { id = "h", type = "number" },
    { id = "label", type = "text" }, { id = "color", type = "text" },
}
local CUE_SCHEMA = { { id = "at", type = "int", min = 0 }, { id = "id", type = "text" } }
local CAPTION_SCHEMA = { { id = "from", type = "int", min = 0 }, { id = "to", type = "int", min = 0 }, { id = "text", type = "text" } }
local FRAME_SCHEMA = { { id = "picture", type = "picture" }, { id = "ms", type = "int", min = 1 } }

K.register("structure", "media", {
    prefix = "media",
    schema = {
        { id = "id", type = "text", default = "media", group = "recording", label = "Screen part's id", help = "The screen part's id, which its controls' ids begin with." },
        { id = "film", type = "picture", group = "recording", label = "Film (a sprite, or a picture)", help = "The film shown: a sprite of frames, or one picture." },
        { id = "frames", type = "list", group = "recording", label = "Pictures in turn", items = FRAME_SCHEMA, help = "Pictures shown in turn, in place of a film." },
        { id = "frame_ms", type = "int", min = 1, group = "recording", label = "A frame's time (ms)", help = "How long each frame is shown, in milliseconds." },
        { id = "sound", type = "sound", group = "recording", help = "The sound played with it." },
        { id = "length_ms", type = "int", min = 0, group = "recording", label = "Length (ms; else the sound's or the film's)", help = "How long it lasts, in milliseconds; none: the sound's or the film's length." },
        { id = "start_ms", type = "int", default = 0, min = 0, group = "recording", by_level = true, help = "Where it begins, in milliseconds." },
        { id = "autoplay", type = "bool", default = false, group = "recording", help = "On: it plays as the puzzle opens." },
        { id = "loop", type = "bool", default = false, group = "recording", help = "On: it begins again as it ends." },
        { id = "speed", type = "number", default = 1, min = 0, group = "playing", label = "Play speed", help = "How fast it plays (1: its own speed)." },
        { id = "wind_speed", type = "number", default = 4, min = 1, group = "playing", by_level = true, label = "Winding speed", help = "How fast winding forward or back goes." },
        { id = "wind_sound", type = "choice", choices = { "mute", "fast" }, default = "mute", group = "playing", help = "While winding: mute, or the sound played fast." },
        { id = "step_ms", type = "int", default = 1000, min = 1, group = "playing", by_level = true, label = "Back and forward by (ms)", help = "How far the back and forward controls move it, in milliseconds." },
        { id = "snap_ms", type = "int", default = 0, min = 0, group = "playing", label = "The bar's times rounded to (ms)", help = "The times the bar is set to are rounded to this, in milliseconds." },
        { id = "volume", type = "int", default = 100, min = 0, max = 100, group = "sound", help = "How loud its sound plays (0 to 1)." },
        { id = "channel", type = "int", default = 9, min = 3, max = 9, group = "sound", help = "The sound channel it plays on." },
        { id = "sound_kind", type = "choice", choices = { "effects", "music", "voice" }, default = "effects", group = "sound", help = "Which of the player's volume settings it follows: effects, music or voice." },
        { id = "bands", type = "list", default = {}, group = "sound", items = BAND_SCHEMA, help = "Bands of the sound turned up or down by parts (a radio's stations, a mixer's tracks)." },
        { id = "controls", type = "list", default = { "rewind", "play", "pause", "wind" }, group = "controls", items = CONTROL_SCHEMA, help = "The controls drawn: play, pause, stop, back, forward, wind..." },
        { id = "screen_does", type = "choice", choices = { "toggle", "none" }, default = "toggle", group = "controls", help = "A click on the screen: toggle plays or pauses; none: nothing." },
        { id = "scrub", type = "bool", default = true, group = "controls", label = "A bar to scrub along", help = "On: a bar is drawn to scrub along." },
        { id = "bar_h", type = "int", default = 14, min = 4, group = "controls", help = "The bar's height, in points." },
        { id = "button_w", type = "int", default = 56, min = 8, group = "controls", help = "A control's width, in points." },
        { id = "button_h", type = "int", default = 40, min = 8, group = "controls", help = "A control's height, in points." },
        { id = "cues", type = "list", default = {}, group = "cues", items = CUE_SCHEMA, help = "Times that raise an event as play passes them (each { at_ms, id })." },
        { id = "show_cues", type = "bool", default = false, group = "cues", label = "Cues marked on the bar", help = "On: the cues are marked on the bar." },
        { id = "captions", type = "list", default = {}, group = "cues", items = CAPTION_SCHEMA, help = "Lines shown at times as it plays (each { at_ms, text, ms })." },
        { id = "show_time", type = "bool", default = true, group = "screen", help = "On: the time played is shown." },
        { id = "x", type = "number", group = "screen", help = "The screen's left, in points." }, { id = "y", type = "number", group = "screen", help = "The screen's top, in points." },
        { id = "w", type = "number", default = 640, group = "screen", help = "The screen's width, in points." }, { id = "h", type = "number", default = 360, group = "screen", help = "The screen's height, in points." },
        { id = "color", type = "text", group = "screen", help = "The screen's color where no picture is shown." },
    },
    build = build,
    tick = tick,
    reset = reset,
})

K.add_event("media")
K.add_event("cue")
K.add_event("ended")

-- The puzzle's own calls for the maker's parts (p.media.control, seek, time, length); a puzzle left or finished
-- stops its recordings' sounds.
K.base_hook("media", {
    enter = function(p)
        stop_strays()
        p.media = {
            control = function(id, does) K.media.control(p, id, does) end,
            seek = function(id, ms) K.media.seek(p, id, ms) end,
            time = function(id) return K.media.time(p, id) end,
            length = function(id) return K.media.length(p, id) end,
        }
        for _, name in ipairs({ "finish", "leave" }) do
            local own = p[name]
            if own then
                p[name] = function(...)
                    stop_all_of(p)
                    return own(...)
                end
            end
        end
    end,
})
end
