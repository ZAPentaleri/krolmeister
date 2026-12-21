-- Part of the Krolmeister Project (2019-2026).
-- ── clicks and sliders ────────────────────────────────────────────────────
-- The click, if any, goes to the topmost button under it; a click anywhere on a panel is kept from the scene.
-- A slider follows the pointer while the button is held on it, and is told when it is let go.
local dragging = nil
local function slide(w, x)
    local o = widgetRect(w)
    local low, high = tonumber(w.c.min) or 0, tonumber(w.c.max) or 100
    local share = math.max(0, math.min(1, (x - o.left) / math.max(o.right - o.left, 1)))
    local value = math.floor(low + (high - low) * share + 0.5)
    if value ~= w.value then
        w.value = value
        tell(w, "default", value)
    end
end
-- (Games 22 and D01: a press sets the slider from the pointer at once and keeps the grip, the handle's place against
-- the pointer's, while it is dragged; the wheel moves it a step a notch. Games 19, 20, 21 and D02 the same, their
-- slider's pointer handling being D01's and 22's.)
function KrolBoot.sliderGrip(w, x)
    if not krol.feature.sliderKeepsGrip then return 0 end
    local o = widgetRect(w)
    local low, high = tonumber(w.c.min) or 0, tonumber(w.c.max) or 100
    if not o or high == low then return 0 end
    return o.left + ((tonumber(w.value) or low) - low) / (high - low) * math.max(o.right - o.left, 1) - x
end
function KrolBoot.sliderWheel(w, notches)
    local low, high = tonumber(w.c.min) or 0, tonumber(w.c.max) or 100
    -- (Game 22: the value goes up by one a notch as the wheel turns away from the player, and the script is told
    -- "default". The first Dossier game keeps the published framework's way, down as the wheel turns away.
    -- Games 19, 20, 21 and D02 the same as the first Dossier game.)
    local step = krol.feature.sliderWheelUpAway and notches or -notches
    local value = math.max(low, math.min(high, (tonumber(w.value) or low) + step))
    if value ~= w.value then
        w.value = value
        tell(w, "default", value)
    end
end
-- (Games 19 to 22 and the Dossier games: a key going down on the focused slider. Page Up, Page Down, End, Home and the
-- four arrows are its keys; each sets its value and runs on into the settings after it, as the interface's own steps
-- do, in this order: Home its least, End its most, Left and Down one less, Up and Right one more, Page Down a page
-- less, Page Up a page more, the page a tenth of its span (cut toward zero) but at least 10. Each setting is kept
-- within the span and told ("default") when it changes; then "sliderReleased" is told whatever came of it. True when
-- the key is one of its keys.)
function KrolBoot.sliderKey(w, code)
    local low, high = tonumber(w.c.min) or 0, tonumber(w.c.max) or 100
    -- (Games 23, 24, 25 and 01R: a key going down on the focused slider: Home to its least, End to its most, Left and
    -- Down one less, Up and Right one more, no other key; the setting kept within its least and most, told "default"
    -- when it changed and "sliderReleased" after; the key is never taken, so it goes on (Tab among others).)
    if krol.feature.sliderKeysPassOn then
        local to = ({ [36] = low, [35] = high })[code]
        local v = tonumber(w.value) or low
        if code == 37 or code == 40 then to = v - 1 elseif code == 38 or code == 39 then to = v + 1 end
        if to == nil then return false end
        to = math.max(low, math.min(high, to))
        if to ~= w.value then
            w.value = to
            tell(w, "default", to)
        end
        tell(w, "sliderReleased", w.value)
        return false
    end
    local order = { [36] = 1, [35] = 2, [37] = 3, [40] = 3, [38] = 4, [39] = 4, [34] = 5, [33] = 6 }
    local from = order[code]
    if not from then return false end
    local span = high - low
    local page = span / 10
    page = page < 0 and math.ceil(page) or math.floor(page)
    if page < 10 then page = 10 end
    local function set(v)
        v = math.max(low, math.min(high, v))
        if v ~= w.value then
            w.value = v
            tell(w, "default", v)
        end
    end
    for k = from, 6 do
        local v = tonumber(w.value) or low
        if k == 1 then set(low) elseif k == 2 then set(high) elseif k == 3 then set(v - 1)
        elseif k == 4 then set(v + 1) elseif k == 5 then set(v - page) else set(v + page) end
    end
    tell(w, "sliderReleased", w.value)
    return true
end

