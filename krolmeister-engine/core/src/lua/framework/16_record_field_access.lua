-- Part of the Krolmeister Project (2019-2026).
-- ── reading and writing a record's fields (games 26 to 32) ─────────────────────────────────────────────────
-- The prelude's reader and writer, with these in front of them for the fields above, the stages' sinLerp, the
-- slider's fields and the animator. (`active` read: see `KrolBoot.isOn`.)
local rawRead, rawWrite = KrolBoot.recordReader, KrolBoot.recordWriter
local localFields = { localAlpha = true, localEnabled = true, localVisible = true, localPaused = true }
local sliderFixed = { percent = "set_percent", knobMax = "set_knob_max", knobArea = "set_knob_area", hs = "set_hs",
                      knobOvl = "set_knob_ovl", baseOvl = "set_base_ovl" }
if krol.feature.sliderKnobStep then sliderFixed.knobStep = "set_knob_step" end
local setKnob, percentOf  -- (the slider's, below)
-- The interface kinds' work (below), and the fields of each kind that cannot be set, each an error of the original's
-- (its name in the package: "set_" and the field's name in lower case, words parted by "_"), as in games 26 and
-- 31.
local ui = {}
local kindFixed = {
    NavLogic = { "hotspot", "mouseOver", "down", "done", "Reset", "ResetInactive", "Restart" },
    CheckBox = { "checkbox", "hs", "upOvl", "baseOvl", "downOvl", "overOvl", "selectedOvl", "text" },
    RadioButton = { "radio", "hs", "upOvl", "baseOvl", "downOvl", "overOvl", "selectedOvl", "text", "groupName" },
    EditBox = { "editbox", "onScreen", "baseOvl", "cursor", "fontIdx", "caretColor", "selectionBgColor",
                "disabledSelectionBgColor", "selectedColor", "unselectedColor", "disabledSelectedColor",
                "disabledUnselectedColor", "SelectAll", "EndSelection" },
    IntGrid = { "intgrid", "area", "ovl", "dimensions", "tileSize", "Fill", "Min", "Max", "Sum" },
}
-- (The tile, games 30 to 32; isLeft, games 31 and 32: as each game has them.)
if krol.feature.hotspotCursorTile then table.insert(kindFixed.NavLogic, "cursorTile") end
if krol.feature.buttonIsLeft then kindFixed.Button = { "button", "isLeft" } end
-- (Games 31 and 32: a radio button's groupName can be set; see the writer below.)
if krol.feature.radioGroupNameSettable then table.remove(kindFixed.RadioButton) end
-- (Games 31 and 32: an overlay's Draw, Copy, DeleteCopy, GetCopies and DefaultRects cannot be set, each the original's
-- error.)
if krol.feature.overlayCopies then kindFixed.Overlay = { "overlay", "Draw", "Copy", "DeleteCopy", "GetCopies", "DefaultRects" } end
-- (Games 26 to 30: Draw cannot be set, nor DefaultRects in game 30, each the original's error.)
if krol.feature.overlayOnlyDrawFixed then kindFixed.Overlay = { "overlay", "Draw" } end
if krol.feature.overlayDrawAndDefaultRectsFixed then kindFixed.Overlay = { "overlay", "Draw", "DefaultRects" } end
local function fixedName(k)
    local s = string.gsub(k, "(%u)", function(c) return "_" .. string.lower(c) end)
    return "set_" .. string.gsub(s, "^_", "")
end
for _, list in pairs(kindFixed) do
    for i = 2, #list do list[list[i]] = fixedName(list[i]) end
end
-- (Methods only some kinds have.)
local kindMethods = { DrawRect = "Override", DrawLine = "Override", DrawTri = "Override", DrawCircle = "Override",
                      SelectAll = "EditBox", EndSelection = "EditBox", Fill = "IntGrid", Min = "IntGrid", Max = "IntGrid",
                      Sum = "IntGrid", Draw = "Overlay" }
if krol.feature.overlayCopies then kindMethods.Copy, kindMethods.DeleteCopy, kindMethods.GetCopies = "Overlay", "Overlay", "Overlay" end
if krol.feature.overlayCopies or krol.feature.overlayDrawAndDefaultRectsFixed then kindMethods.DefaultRects = "Overlay" end
-- (Game 32: a hotspot's AddKey and RemoveKey, which cannot be set.)
if krol.feature.hotspotKeys then
    kindMethods.AddKey, kindMethods.RemoveKey = "NavLogic", "NavLogic"
    table.insert(kindFixed.NavLogic, "AddKey")
    table.insert(kindFixed.NavLogic, "RemoveKey")
    kindFixed.NavLogic.AddKey, kindFixed.NavLogic.RemoveKey = fixedName("AddKey"), fixedName("RemoveKey")
end
-- (Setting any of these marks an overlay combiner to be combined again, whatever the value.)
local combinerSet = { rgbSource = true, alphaSource = true, rgbOvl = true, alphaOvl = true, rgbTree = true,
                      alphaTree = true, invertAlpha = true }
-- (A hotspot's four pointers, each logged at its setting when it names none that exists.)
local cursorFields = { startCursor = true, downCursor = true, dragOnCursor = true, dragOffCursor = true }
local function reader(u, k)
    local r = krol.backing(u)
    if k == "active" then return r.localEnabled ~= false and r.localVisible ~= false and r.localPaused ~= true end
    if r.krolSlave and slaveGets[k] then programError("record-errors", slaveGets[k], 4) end
    if k == "sinLerp" and krol.feature.recordStages then programError("ar-fields", "get_sin_lerp", 4) end
    if k == "percent" and r.kind == "Slider" then return percentOf(r) end
    -- (A text's letters drawn and their color, and games 28 to 32's film's frames a second: see `KrolBoot.textSet`
    -- and `KrolBoot.filmRateMade`.)
    if r.kind == "Text" and (k == "renderStartIdx" or k == "renderLen" or k == "overrideFontColor") then
        return KrolBoot.textField(r, k)
    end
    if k == "framerate" and r.kind == "Movie" and krol.feature.filmFrameRate then return r.krolFps or 15 end
    if k == "animator" and krol.feature.recordAnimator then return animatorOf(u, r) end
    if kindMethods[k] and r.kind ~= kindMethods[k] then return nil end
    -- (A rectangle field (onScreen, source) is given as a new rectangle, its four numbers copied, so changing what
    -- was read leaves the record's own as it was.)
    if krol.feature.recordRectsCopied then
        local v = rawRead(u, k)
        if rawmeta(v) == Rect then return Rect:New(v.left, v.top, v.right, v.bottom) end
        return v
    end
    return rawRead(u, k)
end
-- (Games 26 to 32: a record keeps its rectangles as values: one given is copied, one read is a new one; see the reader.)
local rectFields = krol.feature.recordRectsCopied and { onScreen = true, source = true } or nil
local function writer(u, k, v)
    local r = krol.backing(u)
    if rectFields and rectFields[k] and rawmeta(v) == Rect then v = Rect:New(v.left, v.top, v.right, v.bottom) end
    local fixed = fixedFields[k]
    if fixed then programError("ar-fields", fixed, 4) end
    if r.krolSlave and slaveSets[k] then programError("record-errors", slaveSets[k], 4) end
    -- (`active` set to a function keeps it, asked each frame; anything else drops a kept one and sets the three local
    -- fields at once from its truth.)
    if k == "active" then
        if type(v) == "function" then return rawWrite(u, k, v) end
        r.test = true
        return setActive(r, v)
    end
    if localFields[k] then return setLocal(u, k, v) end
    if k == "localTransform" then
        if krol.feature.recordStages and r.steps and #r.steps > 0 then programError("ar-fields", "local_transform_stages", 4) end
        return setLocal(u, k, v)
    end
    if k == "sinLerp" and krol.feature.recordStages then programError("ar-fields", "set_sin_lerp", 4) end
    if k == "z" then
        r.z, r.keyZ = v, v
        return
    end
    if r.kind == "Slider" then
        if sliderFixed[k] then programError("slider", sliderFixed[k], 4) end
        if k == "knobPos" then return setKnob(u, r, v) end
    end
    local fixedOfKind = kindFixed[r.kind]
    if fixedOfKind and fixedOfKind[k] then programError(fixedOfKind[1], fixedOfKind[k], 4) end
    -- (A hotspot's `cursor` set is its start and down pointers both, the drag ones cleared.)
    if k == "cursor" and r.kind == "NavLogic" then return ui.setCursor(r, v) end
    if cursorFields[k] and r.kind == "NavLogic" then
        rawWrite(u, k, v)
        return ui.cursorNamed(k, v, r)
    end
    if combinerSet[k] and r.kind == "OverlayCombiner" then r.krolRecombine = true end
    if k == "isSelected" and (r.kind == "CheckBox" or r.kind == "RadioButton") then return ui.setSelected(u, r, v) end
    -- (Games 31 and 32: a radio button's groupName set deselects it first when it is selected, letting its old name go,
    -- then takes the new name.)
    if k == "groupName" and r.kind == "RadioButton" then
        KrolBoot.radioDeselect(u, r)
        return rawWrite(u, k, v)
    end
    if k == "enteredString" and r.kind == "EditBox" then return ui.setEntered(u, r, v) end
    -- (A text's letters drawn and their color, and games 28 to 32's film's frames a second: see `KrolBoot.textSet`
    -- and `KrolBoot.filmRateSet`.)
    if r.kind == "Text" and (k == "renderStartIdx" or k == "renderLen" or k == "overrideFontColor") then
        return KrolBoot.textSet(r, k, v)
    end
    if k == "framerate" and r.kind == "Movie" and krol.feature.filmFrameRate then return KrolBoot.filmRateSet(r, v) end
    -- (A strip's `frame` or `fps` set: the frame, its share and the play's end time again at once, as the original's
    -- setter does: `KrolBoot.stripSet`.)
    if (k == "frame" or k == "fps") and r.kind == "AnimOverlay" then
        rawWrite(u, k, v)
        KrolBoot.stripSet(r, k)
        return
    end
    -- (A film's `volume` set reaches its own sound track at once, with the effects loudness of that moment.)
    if k == "volume" and r.kind == "Movie" then
        rawWrite(u, k, v)
        if r.movieId and r.filmVolume then
            r.filmVolume = KrolBoot.filmVolume(r)
            krol.movie_volume(r.movieId, r.filmVolume)
        end
        return
    end
    -- (Games 29 to 32: a sound record's `volume` or `pitch` set is the value it plays at, whatever it was before:
    -- `KrolBoot.soundSet` in prelude/34_sounds_and_captions.lua. The value is taken by Lua's number check:
    -- a number, or a text Lua reads as one, kept as the number; anything else is Lua's argument error for the value's
    -- place, -1, under no name, at the script's place.)
    if (k == "volume" or k == "pitch") and r.kind == "Sound" and krol.feature.soundSetLive then
        local n = tonumber(v)
        if n == nil then KrolBoot.typeError(3, -1, "?", "number", v, true) end
        rawWrite(u, k, n)
        KrolBoot.soundSet(r, k, n)
        return
    end
    -- (Games 29 to 32: a sound record's `group` set is kept, and read at its sound's next start; see
    -- `KrolBoot.soundRecordKind`.)
    if k == "group" and r.kind == "Sound" and krol.feature.soundGroupKept then r.krolGroupKept = true end
    return rawWrite(u, k, v)
end
-- A record's making table, as in game 31, in three steps after the kind's own maker: (1) a name of the kind's own list
-- (`kindRefused`, each game's as its record makers add them), then one every record keeps for itself (`baseRefused`, by
-- game), each in its order, present in the table is the original's error naming the first; (2) every entry keyed by a
-- text or a number is kept as it is among the record's fields, no setter asked (the prelude's `record` has copied them
-- so), any other key the original's error naming the record by its localName; (3) localEnabled, localVisible,
-- localPaused, localAlpha, z, keyZ, localTransform and active, those given, are set in that order as a later setting
-- sets them. Each error is raised at the script's place; the localName named is the one the record was given at its
-- making (`KrolBoot.nameChild`).
local baseRefused = { "uniqueAlias", "name", "enabled", "visible", "alpha", "paused", "transform", "invTransform",
                      "localInvTransform", "Clean", "Send", "TrySend", "SendAsAlias", "TrySendAsAlias", "RegisterAlias",
                      "DeregisterAlias" }
for _, k in ipairs(krol.feature.refusesStageNames and { "blendedTransform", "Blend", "FinishBlend", "IsBlending", "PushTranslation",
                                    "PushRotation", "PushScale", "PushAlpha", "RemoveAllStages" }
                   or krol.feature.refusesBlendedTransform and { "blendedTransform", "animator" } or { "Detach", "animator" }) do
    baseRefused[#baseRefused + 1] = k
end
local kindRefused = {
    Override = { "done", "Done", "DrawRect", "DrawLine", "DrawTri", "DrawCircle", "Reset", "ResetInactive", "Restart" },
    NavLogic = krol.feature.hotspotCursorTile and { "mouseOver", "down", "done", "cursorTile", "Reset", "ResetInactive", "Restart" }
               or { "mouseOver", "down", "done", "Reset", "ResetInactive", "Restart" },
    Timer = { "t", "elapsed", "done", "Reset", "ResetInactive", "Restart" },
    Sound = { "StopIfPlaying", "Reset", "ResetInactive", "Restart", "duration", "endTime", "done" },
    Movie = { "frame", "frames", "done", "Reset", "ResetInactive", "Restart" },
    AnimOverlay = { "source", "frame", "endTime", "frames", "fps", "done", "Reset", "ResetInactive", "Restart" },
    Xsheet = { "frame", "lastFrame", "Reset", "Restart" }, Summary = { "frame", "onScreen" }, Text = { "bounds" },
    Slider = { "percent", "knobMax" },
    Overlay = krol.feature.overlayCopies and { "Copy", "DeleteCopy", "GetCopies", "Draw" } or { "Draw" },
    EditBox = { "SelectAll", "EndSelection" }, Transformer = { "Attach" },
    Physics = { "CreateBody", "DestroyBody", "CreateJoint", "DestroyJoint", "FastForward" },
    Particle = { "timestep", "count", "FastForward", "AddAngle", "AddColor", "AddDrag", "AddFade", "AddForce",
                 "AddPlaneCollision", "AddPosition", "AddPositionPerspective", "AddRevolve", "AddScale", "AddScript",
                 "AddSources", "AddTurbulence", "AddVelocity", "AddPath" },
}
if krol.feature.soundPlayInstance then table.insert(kindRefused.Sound, 1, "PlayInstance") end
if krol.feature.filmFrameInMaking then table.remove(kindRefused.Movie, 1) end
-- (Game 32's five more particle names at the list's end, as its maker adds them last.)
if krol.feature.particleRadialSet then
    table.remove(kindRefused.AnimOverlay, 5)
    for _, k in ipairs({ "AddRotate", "AddRadialPosition", "AddRadialVelocity", "AddRadialForce", "AddScaleFade" }) do
        kindRefused.Particle[#kindRefused.Particle + 1] = k
    end
end
if krol.feature.processRefusedNames then kindRefused.Process = { "done", "Reset", "ResetInactive", "Restart" } end
if krol.feature.intGrid then kindRefused.IntGrid = { "Fill", "Min", "Max", "Sum", "dimensions" } end
-- (Games 30 to 32: `table.keysort(keys, count, caseless)`, which their List_SC's Sort calls, alike in games 30 to 32:
-- for each i from 1 to count, keys[i] becomes a list of parts: a number one number part, a string one string part, a
-- table one part for each of its items 1 to #t (a number or a string as above, anything else a part of the first kind),
-- anything else (nil among them) one part of the first kind. Parts compare by kind first (the first kind, then numbers,
-- then strings), then numbers by value and strings byte by byte (with caseless given true, as the C library's
-- case-blind compare, the letters A to Z taken as lower case); lists compare part by part, a list that ends first being
-- the lesser. The indices are put in that order by a stable sort, and a new table answers the original index at each
-- place.)
if krol.feature.tableKeysort then
    _G.table.keysort = function(keys, count, caseless)
        count = math.floor(tonumber(count) or 0)
        caseless = caseless and true or false
        local function part(v)
            if type(v) == "number" then return { 1, v } end
            if type(v) == "string" then return { 2, caseless and string.lower(v) or v } end
            return { 0, 0 }
        end
        local lists = {}
        for i = 1, count do
            local v = keys[i]
            local list = {}
            if type(v) == "table" then
                for j = 1, #v do list[j] = part(v[j]) end
            else
                list[1] = part(v)
            end
            lists[i] = list
        end
        local function less(a, b)
            local la, lb = lists[a], lists[b]
            for k = 1, math.min(#la, #lb) do
                local pa, pb = la[k], lb[k]
                if pa[1] ~= pb[1] then return pa[1] < pb[1] end
                if pa[1] ~= 0 and pa[2] ~= pb[2] then return pa[2] < pb[2] end
            end
            return #la < #lb
        end
        local order = {}
        for i = 1, count do order[i] = i end
        local function merge(lo, hi)
            if hi - lo < 1 then return end
            local mid = math.floor((lo + hi) / 2)
            merge(lo, mid)
            merge(mid + 1, hi)
            local left, i, j = {}, 1, mid + 1
            for k = lo, mid do left[k - lo + 1] = order[k] end
            local at = lo
            while i <= #left and j <= hi do
                if less(order[j], left[i]) then
                    order[at], j = order[j], j + 1
                else
                    order[at], i = left[i], i + 1
                end
                at = at + 1
            end
            while i <= #left do
                order[at], i, at = left[i], i + 1, at + 1
            end
        end
        merge(1, count)
        return order
    end
end
local appliedLast ={ "localEnabled", "localVisible", "localPaused", "localAlpha", "z", "keyZ", "localTransform", "active" }
local function scriptError(msg)
    for lv = 2, 40 do
        local info = debug.getinfo(lv, "S")
        if info == nil then break end
        if string.sub(tostring(info.source), 1, 1) ~= "=" then error(msg, lv) end
    end
    error(msg, 0)
end
KrolBoot.scriptError = scriptError  -- (also games 29 to 32's sound record, prelude/34_sounds_and_captions.lua's `KrolBoot.soundPick`)
function KrolBoot.checkMadeFields(u)
    local r = krol.backing(u)
    local given = r.madeWith or {}
    local function refuse(k)
        scriptError(string.format(word("ar-fields", "make_method", "field '%s' cannot be given at a making"), k))
    end
    for _, k in ipairs(kindRefused[r.kind] or {}) do
        if given[k] ~= nil then refuse(k) end
    end
    for _, k in ipairs(baseRefused) do
        if given[k] ~= nil then refuse(k) end
    end
    for k in pairs(given) do
        if type(k) ~= "string" and type(k) ~= "number" then
            scriptError(string.format(word("ar-fields", "make_key", "a field of record %s was given a key that is not a text"), tostring(r.localName)))
        end
    end
    -- (The rectangles a making table gives are kept as copies of their own.)
    for k in pairs(rectFields or {}) do
        local v = rawget(r, k)
        if rawmeta(v) == Rect then r[k] = Rect:New(v.left, v.top, v.right, v.bottom) end
    end
    for _, k in ipairs(appliedLast) do
        if given[k] ~= nil then
            local ok, why = pcall(writer, u, k, given[k])
            if not ok then scriptError((string.gsub(tostring(why), "^[^\n]-:%d+: ", "", 1))) end
        end
    end
end
do
    local guarded = { localTransform = true, sinLerp = true, z = true, knobPos = true, cursor = true, isSelected = true,
                      enteredString = true, keyZ = true, active = true, volume = true, pitch = true, group = true,
                      renderStartIdx = true, renderLen = true, overrideFontColor = true, framerate = true }
    for k in pairs(fixedFields) do guarded[k] = true end
    for k in pairs(localFields) do guarded[k] = true end
    for k in pairs(sliderFixed) do guarded[k] = true end
    for k in pairs(combinerSet) do guarded[k] = true end
    for k in pairs(cursorFields) do guarded[k] = true end
    for _, list in pairs(kindFixed) do
        for i = 2, #list do guarded[list[i]] = true end
    end
    -- (The rectangle fields read and set through the reader and the writer, which copy them.)
    local readGuarded = rectFields
    for k in pairs(rectFields or {}) do guarded[k] = true end
    krol.record_meta(inner.RecordMeta, reader, writer, guarded, readGuarded)
end
-- A record attached to another is its child: what it shows follows its parent's at once.
do
    local rawAttach = Methods.Attach
    function Methods:Attach(...)
        rawAttach(self, ...)
        for _, c in ipairs({ ... }) do
            local cr = krol.backing(c)
            if cr then refresh(cr) end
        end
    end
    -- (Games 31 and 32, as in game 32: `Detach()` puts the record back under its scene, attached to
    -- none, and answers nothing.)
    if krol.feature.recordDetach then
        function Methods:Detach()
            local r = krol.backing(self)
            local p = r.attachedTo and krol.backing(r.attachedTo)
            if p and p.attached then
                for i = #p.attached, 1, -1 do
                    if p.attached[i] == self then table.remove(p.attached, i) end
                end
            end
            r.attachedTo = nil
            refresh(r)
        end
    end
end
-- (Pause and Play set the record's localPaused, of every kind.)
function Methods:Pause() setLocal(self, "localPaused", true) end
function Methods:Play() setLocal(self, "localPaused", false) end

