-- Part of the Krolmeister Project (2019-2026).
-- ── what can be clicked this frame ──────────────────────────────────────────
-- Everything that takes a click is drawn and listed in the same pass: each target has a key (for tests and the
-- editor: "place:door", "item:key", "reply:1", "button:menu"...), a rectangle or a polygon, a pointer kind and what
-- a click does. The last listed is the topmost; a panel lists a blocker over all first, so nothing under it is hit.
R.targets = {}

function R.target(t)
    if R.move_target then R.move_target(t) end
    R.targets[#R.targets + 1] = t
    return t
end
-- A target that takes every click on its box: what is drawn later is over it. A blocker over the whole screen (a
-- panel, an ending) also starts the keyboard's list of controls afresh, so that only what is over it takes the focus.
function R.blocker(key, x, y, w, h)
    if not x and R.focus_list then R.focus_list = {} end
    return R.target({ key = key or "blocker", x = x or 0, y = y or 0, w = w or R.W, h = h or R.H, pointer = "arrow", act = function() end })
end

local function inside_poly(pts, px, py)
    local n, hit = #pts / 2, false
    local j = n
    for i = 1, n do
        local xi, yi, xj, yj = pts[i * 2 - 1], pts[i * 2], pts[j * 2 - 1], pts[j * 2]
        if (yi > py) ~= (yj > py) and px < (xj - xi) * (py - yi) / (yj - yi) + xi then hit = not hit end
        j = i
    end
    return hit
end

function R.hits(t, x, y)
    if t.poly then return inside_poly(t.poly, x, y) end
    return x >= t.x and y >= t.y and x < t.x + t.w and y < t.y + t.h
end

function R.target_at(x, y)
    for i = #R.targets, 1, -1 do
        local t = R.targets[i]
        if R.hits(t, x, y) then return t end
    end
    return nil
end

-- ── scenes, facings and changes between them ────────────────────────────────
-- A change asked for is made at the end of the frame (neo.go, neo.push, neo.pop, neo.turn).
R.pending = nil

function neo.go(scene, facing)
    if type(scene) == "table" then scene, facing = scene[1], scene[2] end
    R.pending = { kind = "go", scene = scene, facing = facing }
end
-- A close-up: the scene now is kept, and neo.pop (or the close-up's "back" edge) returns to it.
function neo.push(scene, facing)
    R.pending = { kind = "push", scene = scene, facing = facing }
end
function neo.pop()
    R.pending = { kind = "pop" }
end
-- Turns to the next facing (1), the one before (-1), or one by its id.
function neo.turn(which)
    R.pending = { kind = "turn", which = which }
end

function R.scene_def(id) return R.D.scenes[id or S.scene] end

local function first_facing(def)
    if type(def.facings) == "table" and def.facings[1] then return def.start_facing or def.facings[1].id end
    return nil
end

function R.facing_def(def, id)
    if type(def.facings) ~= "table" then return nil end
    for i, f in ipairs(def.facings) do
        if f.id == id then return f, i end
    end
    return nil
end

function R.enter(scene, facing)
    local def = R.D.scenes[scene]
    if not def then
        R.log("no scene named " .. tostring(scene))
        return
    end
    local leaving = R.D.scenes[S.scene]
    if leaving and leaving ~= def and leaving.on_leave then R.run(leaving.on_leave) end
    S.scene = scene
    S.facing = facing or first_facing(def)
    S.visited[scene] = (S.visited[scene] or 0) + 1
    R.log("scene: " .. scene .. (S.facing and (" (" .. S.facing .. ")") or ""))
    if def.music then neo.music(def.music) end
    if def.on_enter then R.run(def.on_enter, def) end
    local f = R.facing_def(def, S.facing)
    if f and f.on_enter then R.run(f.on_enter, f) end
end

function R.apply_pending()
    for _ = 1, 4 do
        local p = R.pending
        if not p then return end
        R.pending = nil
        if p.kind == "go" then
            -- (Going somewhere leaves every close-up open.)
            S.stack = {}
            R.enter(p.scene, p.facing)
        elseif p.kind == "push" then
            if S.scene then S.stack[#S.stack + 1] = { S.scene, S.facing } end
            R.enter(p.scene, p.facing)
        elseif p.kind == "pop" then
            local back = table.remove(S.stack)
            if back then R.enter(back[1], back[2]) end
        elseif p.kind == "turn" then
            local def = R.scene_def()
            if def and type(def.facings) == "table" and #def.facings > 0 then
                local _, i = R.facing_def(def, S.facing)
                i = i or 1
                local to
                if type(p.which) == "number" then
                    to = def.facings[(i - 1 + p.which) % #def.facings + 1].id
                else
                    to = p.which
                end
                S.facing = to
                R.log("facing: " .. tostring(to))
                local f = R.facing_def(def, to)
                if f and f.on_enter then R.run(f.on_enter, f) end
            end
        end
    end
end

-- The view now: the scene's picture or sketch, its description and its click places, with the facing's over them.
function R.view()
    local def = R.scene_def()
    if not def then return nil end
    local f = R.facing_def(def, S.facing)
    local v = { def = def, facing = f }
    v.picture = R.value((f and f.picture) or (not f and def.picture) or nil)
    v.description = R.value((f and f.description) or def.description)
    v.color = R.value((f and f.color) or def.color) or "slate"
    v.places = {}
    if type(def.places) == "table" then
        for _, p in ipairs(def.places) do v.places[#v.places + 1] = p end
    end
    if f and type(f.places) == "table" then
        for _, p in ipairs(f.places) do v.places[#v.places + 1] = p end
    end
    return v
end

-- Whether a click place is live just now.
function R.live(p)
    if p.when and not R.value(p.when, p) then return false end
    if p.take and S.got[p.take] then return false end
    return true
end

-- The pointer a place shows.
function R.place_pointer(p)
    if S.hand then return "item" end
    if p.pointer then return p.pointer end
    if p.talk then return "talk" end
    if p.take then return "take" end
    if p.go then return "go" end
    if p.zoom then return "zoom" end
    if p.on_click or p.puzzle then return "use" end
    if p.look then return "look" end
    return "use"
end

-- A click on a place: an item in hand is used on it, else what it does.
function R.click_place(p)
    if p.sound then neo.sound(p.sound) end
    if S.hand then
        local item = S.hand
        -- (An item used goes back to the inventory, as the place takes it.)
        if type(p.use) == "table" and p.use[item] then
            S.hand = nil
            R.run(p.use[item], p, item)
            return
        end
        if p.on_item then
            local handled = R.run(p.on_item, item, p)
            if handled ~= false then
                if S.hand == item then S.hand = nil end
                return
            end
        end
        neo.say("player", R.say_text("cannot_use"))
        return
    end
    if p.on_click then
        R.run(p.on_click, p)
        return
    end
    if p.puzzle then
        R.run(p.puzzle, p)
        return
    end
    if p.talk then
        neo.talk(p.talk)
        return
    end
    if p.take then
        neo.give(p.take)
        if p.look then neo.say("player", R.value(p.look, p)) end
        return
    end
    if p.zoom then
        neo.push(p.zoom)
        return
    end
    if p.go then
        neo.go(p.go)
        return
    end
    if p.look then neo.say("player", R.value(p.look, p)) end
end

-- A place's box (or polygon) on the screen.
function R.place_box(p)
    local a = R.area
    if p.poly then
        local pts = {}
        for i = 1, #p.poly, 2 do
            pts[#pts + 1] = p.poly[i] + a.x
            pts[#pts + 1] = p.poly[i + 1] + a.y
        end
        return { poly = pts }
    end
    local r = p.rect or { 0, 0, 0, 0 }
    return { x = r[1] + a.x, y = r[2] + a.y, w = r[3], h = r[4] }
end

-- A place's picture options: its sprite's `frame`, its `warp` (and `alpha`, `blend`), in the scene's points.
local function place_look(p, opacity)
    local o = {}
    for k, v in pairs(type(p.warp) == "table" and p.warp or {}) do o[k] = v end
    o.frame, o.opacity = p.frame, opacity or o.opacity
    return o
end

-- Draws a list of click places and decorations and lists the places as targets (a scene's own places, or a layer's).
function R.draw_places(places, sketch)
    local a = R.area
    local hovered = R.hovered_key
    for _, p in ipairs(places) do
        if p.decor then
            -- (A decoration: drawn where it is, in its turn, but never a click place.)
            if R.live(p) then
                local box = R.place_box(p)
                local pic = R.value(p.picture, p)
                if p.shape or p.draw or (pic and R.sketch_only()) then
                    if box.poly then
                        R.sketch.polygon(box.poly, p.color, nil, false)
                    else
                        R.sketch.shape(p.shape, box.x, box.y, box.w, box.h, p.color, nil, false)
                    end
                end
                if pic then
                    if p.fit and not box.poly then R.picture(pic, box.x, box.y, box.w, box.h, place_look(p, p.opacity), a.x, a.y)
                    else R.picture(pic, box.x or a.x, box.y or a.y, nil, nil, place_look(p, p.opacity), a.x, a.y) end
                end
                if p.text and not box.poly then
                    R.text(R.value(p.text, p), box.x, box.y, box.w, box.h, p.size or 16, p.text_color or "white", p.align or 0, 0, p.bold, true)
                end
            end
        elseif R.live(p) then
            local box = R.place_box(p)
            local key = "place:" .. p.id
            box.key, box.pointer, box.label, box.place = key, R.place_pointer(p), p.label, p
            box.act = function() R.click_place(p) end
            box.right = function()
                if S.hand then S.hand = nil elseif p.look then neo.say("player", R.value(p.look, p)) end
            end
            -- (In a sketch, every place is drawn; over a picture, only those that ask to be, or all in a graybox.)
            if sketch or p.draw or R.graybox() then
                if box.poly then
                    R.sketch.polygon(box.poly, p.color, p.label, hovered == key)
                else
                    R.sketch.shape(p.shape, box.x, box.y, box.w, box.h, p.color, p.label, hovered == key)
                end
            end
            if p.picture then R.picture(R.value(p.picture, p), box.x or a.x, box.y or a.y, nil, nil, place_look(p), a.x, a.y) end
            R.target(box)
        end
    end
end

-- Draws the scene now as its stack of layers (R.layer_stack: `backdrop`, `places`, and the scene's and facing's own
-- `layers`) and lists its places as targets.
function R.draw_scene()
    local v = R.view()
    local a = R.area
    if not v then
        R.fill(a.x, a.y, a.w, a.h, "night")
        return
    end
    R.current_view = v
    local sketch = not (v.picture and not R.sketch_only() and R.picture_size(v.picture))
    R.scene_sketched = sketch
    local list = {}
    for _, L in ipairs(type(v.def.layers) == "table" and v.def.layers or {}) do list[#list + 1] = L end
    for _, L in ipairs(v.facing and type(v.facing.layers) == "table" and v.facing.layers or {}) do list[#list + 1] = L end
    local owner = S.scene
    for _, L in ipairs(R.layer_stack(list, { "backdrop", "places" })) do
        R.draw_layer(owner, L, function(layer)
            if layer.id == "backdrop" then
                if sketch then R.sketch.backdrop(a, v.color) else R.picture(v.picture, a.x, a.y, a.w, a.h) end
            end
            R.layer_own(layer)
            if layer.id == "places" then R.draw_places(v.places, sketch) end
            if type(layer.places) == "table" then R.draw_places(layer.places, sketch) end
        end)
    end
    if sketch then R.sketch.description(v.description, a) end
    -- (The edges: turning, where the scene has facings, and going back from a close-up.)
    local def = v.def
    if def.turn ~= false and type(def.facings) == "table" and #def.facings > 1 then
        R.target({ key = "edge:left", x = a.x, y = a.y, w = 36, h = a.h, pointer = "turn-left", act = function() neo.turn(-1) end })
        R.target({ key = "edge:right", x = a.x + a.w - 36, y = a.y, w = 36, h = a.h, pointer = "turn-right", act = function() neo.turn(1) end })
    end
    if def.back ~= false and (#S.stack > 0 or type(def.back) == "string") then
        R.target({ key = "edge:back", x = a.x + 36, y = a.y + a.h - 34, w = a.w - 72, h = 34, pointer = "back",
            act = function()
                if type(def.back) == "string" then neo.go(def.back) else neo.pop() end
            end })
    end
end
