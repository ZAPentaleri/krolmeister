-- Part of the Krolmeister Project (2019-2026).
-- ── the interface ─────────────────────────────────────────────────────────
-- The game's interface is its own Lua too (the scene UI_Main and what it includes): panels, each with a
-- background and things on it (buttons, pictures, text), made once at the start and then shown, hidden
-- and filled by messages that name them. A message to a panel's background is one to the whole panel.
-- Things are placed from their panel's top left corner. Drawn over the scene, in the order made.
local panels = {}
local widgets = {}
local layPanel, words, fontNamed, faceKind, tell  -- (defined further down; used by what comes before them)
-- (A text record's next character: see StopIfPlaying above.)
function Methods:RevealNext()
    local r = krol.backing(self)
    local text = words(r.text, r.useAutotext ~= false) or ""
    -- (Games 22 to 25, 01R and D01, as game 22 does: no more when the text was made to show whole (`revealAll`,
    -- true unless given false); each step takes any whole marks <...> at the point shown together with the one
    -- character after them.)
    if krol.feature.revealStepsOverMarks then
        if r.revealAll ~= false then return false end
        local at = r.revealed or 0
        if at >= #text then return false end
        while text:sub(at + 1, at + 1) == "<" do
            local close = text:find(">", at + 1, true)
            if not close then break end
            at = close
        end
        r.revealed = math.min(#text, at + 1)
        return true
    end
    if (r.revealed or 0) >= #text then return false end
    r.revealed = (r.revealed or 0) + 1
    return true
end

local PanelMethods = {}
local PanelMeta = { __index = PanelMethods }
-- (Games 22 to 25 and 01R and the first Dossier game, as their interfaces do (packager rule "panel-errors", from the
-- package): a field a script sets on a panel must be named by text; it may be the panel's maker of things, a function,
-- or the interface's error; in games 22 to 25 and 01R also its depth `z`, a number; any other is the interface's error
-- naming it. No shipped script sets any field on a panel. Krolmeister's own fields go in as they are, so a script
-- setting one of those meets no error: unreachable in released play.)
function PanelMeta.__newindex(p, k, v)
    if krol.feature.panelFieldErrors
        and string.sub(tostring((debug.getinfo(2, "S") or {}).source), 1, 1) ~= "=" then  -- (a script's, not ours)
        if type(k) ~= "string" then
            error(string.format("bad argument #2 to '?' (string expected, got %s)", type(k)), 0)
        elseif k == "createObject" then
            if type(v) ~= "function" then
                local w = krol.program_text("panel-errors", "maker_function")
                error(string.format("bad argument #3 to '?' (%s)", (w ~= nil and w ~= "") and w or "a function wanted"), 0)
            end
        elseif k == "z" and krol.feature.panelDepthField then
            if tonumber(v) == nil then
                error(string.format("bad argument #3 to '?' (number expected, got %s)", type(v)), 0)
            end
            v = tonumber(v)
        else
            local w = krol.program_text("panel-errors", "no_field")
            error(string.format((w ~= nil and w ~= "") and w or "a panel has no field %s", k), 0)
        end
    end
    rawset(p, k, v)
end
Panel = {}
function Panel:Regular(config)
    config = config or {}
    local p = setmetatable({ config = config, visible = config.initialState ~= "hidden", enabled = config.initialState ~= "disabled", list = {} }, PanelMeta)
    -- (Games 22 to 25 and 01R: a panel belongs to the scene whose script made it and goes when that scene goes; see
    -- `KrolBoot.dropPanels`. The interface's own, made once at the start, belong to no scene that ends.)
    p.owner = records
    panels[#panels + 1] = p
    return p
end
-- (Games 22 to 25 and 01R: the panels a stream's scene made are taken away as the stream leaves that scene or ends,
-- with every name they gave, as the original does: game 25's ticket search box, made by the computer's ticket program,
-- is not over the jammer's circuit an hour later, nor the sound board's readouts.)
function KrolBoot.dropPanels(owner)
    if not krol.feature.panelsLeaveWithScene then return end
    local keep = {}
    for _, p in ipairs(panels) do
        if p.owner == owner then
            for _, w in ipairs(p.list) do
                local name = w.c.name and string.lower(tostring(w.c.name))
                if name and widgets[name] == w then widgets[name] = nil end
            end
        else
            keep[#keep + 1] = p
        end
    end
    for i = #panels, 1, -1 do panels[i] = nil end
    for i, p in ipairs(keep) do panels[i] = p end
end
-- (A panel whose contents scroll: made as a plain one so far.)
function Panel:Scroll(config)
    local p = Panel:Regular(config)
    p.scrolls = true
    return p
end
-- (Games 26 to 32 have no global Panel.)
if krol.feature.noPanelGlobal then Panel = nil end
-- (Games 22 to 25 and 01R, and games 19, 20, 21 and the two Dossier games (`krol.feature.readOutWritten`; the
-- same reader, writer and message taker in each): a read-out of a value (VarStatic) is written afresh whenever its
-- value is set or its first or second text is: the words before, the value with at least `preDecimal` figures (zeros in
-- front) and `postDecimal` after the point, then the words after, in the interface's own form (from the package,
-- packager rule "read-out"; a package that does not place it writes nothing); a value never set is 0. The words before
-- and after are the game's text table's entries named by the description's `preText` and `postText`, when it has them
-- (the penny counter's "PennyCounter" is in no title's table, so its words after are none). The text so written is
-- shown as it stands, never looked up.)
function KrolBoot.varStaticText(w)
    local width = math.floor(tonumber(w.c.preDecimal) or 0)
    local places = math.floor(tonumber(w.c.postDecimal) or 0)
    if KrolBoot.readOutForm == nil then KrolBoot.readOutForm = krol.program_text("read-out", "value_form") end
    -- (C's width below zero: the figures to the left, padded with spaces; precision below zero: six places; see
    -- krol.fill_value_form.)
    w.text = krol.fill_value_form(KrolBoot.readOutForm, width, places, tonumber(w.value) or 0, w.preText or "",
                                  w.postText or "")
    w.auto = false
end
for _, kind in ipairs({ "Bg", "Button", "Static", "VarStatic", "EditBox", "RadioButton", "ListBox", "CheckBox", "Slider", "ScrollBar" }) do
    PanelMethods["Add" .. kind] = function(self, c)
        c = c or {}
        -- (Games 22 to 25 and 01R and the first Dossier game, as their interfaces do, before the description is read:
        -- a background is refused once the panel holds any other thing, and in games 22 and D01 once it holds a
        -- background too; any other thing is refused while the panel has no background with a name. The interface's
        -- words, packager rule "panel-errors".)
        if krol.feature.panelBackgroundFirst then
            local refused
            if kind == "Bg" then
                if (self.madeCount or 0) > 0 or (self.bg ~= nil and krol.feature.panelOneBackground) then
                    refused = "background_after"
                end
            else
                local named = self.bg and self.bg.c.name
                if named == nil or tostring(named) == "" then refused = "background_first" end
            end
            if refused then
                local w = krol.program_text("panel-errors", refused)
                error((w ~= nil and w ~= "") and w or ("a panel's background is added first, once: " .. refused), 0)
            end
        end
        -- (The description is taken as it stands when the thing is made, not kept by reference: a script may make
        -- several things from one table, changing its name, place and event function between them, as Secrets Can
        -- Kill Remastered's school computer does for its two text boxes. Kept by reference, both boxes became the
        -- second, and the login could never be right. A plain table is copied one level deep.)
        if type(c) == "table" and getmetatable(c) == nil then
            local own = {}
            for k, v in pairs(c) do own[k] = v end
            c = own
        end
        local w = { kind = kind, c = c, panel = self, hidden = c.initialState == "hidden", enabled = c.initialState ~= "disabled",
                    text = c.text, auto = true, overlay = c.overlay, value = c.initialValue }
        self.list[#self.list + 1] = w
        if kind == "Bg" then self.bg = w end
        -- (Each thing but the background takes the panel's next number as it is added, from 1, never given again;
        -- see `KrolBoot.buttonValue`.)
        if kind ~= "Bg" then
            self.madeCount = (self.madeCount or 0) + 1
            w.madePlace = self.madeCount
        end
        if c.name then widgets[string.lower(tostring(c.name))] = w end
        if kind == "ListBox" then w.rows, w.sel, w.first = {}, -1, 0 end
        -- (Games 22 to 25 and 01R, and games 19, 20, 21 and the two Dossier games
        -- (`krol.feature.checkBoxReadsInitiallyChecked`): a checkbox starts checked only when its description's
        -- `initiallyChecked` is the value true, told nothing; it reads no `initialValue`. A read-out of a value asks
        -- the game's text table for its `preText` and `postText` names, a name the table lacks being answered nothing;
        -- see `KrolBoot.varStaticText`.)
        if krol.feature.checkBoxReadsInitiallyChecked and kind == "CheckBox" then w.value = c.initiallyChecked == true end
        if krol.feature.readOutWritten and kind == "VarStatic" then
            for _, part in ipairs({ "preText", "postText" }) do
                local name = c[part]
                if type(name) == "string" and name ~= "" and Autotext[name] ~= nil then w[part] = tostring(Autotext[name]) end
            end
        end
        -- (Games 22 to 25 and 01R, as game 22's interface does: every thing is told "load" once, as it is added to its
        -- panel, with 0 and no text; what its script answers is not a setting (a setting comes back as the game's
        -- "setValue"). It is not told again as its panel shows.)
        if krol.feature.thingsLoadedAtMaking then
            tell(w, "load", 0, "")
        elseif kind == "Slider" then
            local kept = tell(w, "load")
            if kept ~= nil then w.value = kept else tell(w, "default", w.value) end
        end
        return w
    end
end

-- (Games 22 to 25 and 01R: a panel made by the main stream's scene is the scene's: its figures are the scene's own,
-- drawn and clicked through the scene's view (enlarged, below the interface's top strip), as the scene's pictures are.
-- Game 01R's school computer places its text boxes on the login picture's white fields in the
-- scene's figures. The interface's own panels, made as the game starts, keep the screen's figures. Game 22: a stream a
-- script begins hangs inside the scene's view unless begun with `isUI`; only the master interface stream (UIStream) and
-- `isUI` streams keep the screen's figures, so the panels of every other stream (the phone's included) are the scene's.
-- Games 23, 24, 25 and 01R the same (no script of theirs begins a stream with `isUI`). The other games keep only
-- the main stream's panels as the scene's. Game 19's panels all keep the screen's figures:
-- every panel it makes is the interface's, placed by its scripts on the 800 by 600 screen (no scene script of its makes
-- one, by its data).)
local function sceneOwned(p)
    if not (krol.feature.scenePanelsInSceneView and sceneView ~= plainView and p ~= nil and p.owner ~= nil) then return false end
    if krol.feature.streamPanelsInSceneView then
        for k = 1, #streams do
            local st = streams[k]
            if st.records == p.owner then return st.name ~= "UIStream" and not st.isUI end
        end
        return false
    end
    return p.owner == mainStream.records
end
local function panelView(p) if sceneOwned(p) then return sceneView end return uiView end
local function panelPoint(p, x, y)
    if sceneOwned(p) then return inView(sceneView, x, y) end
    return x, y
end

local function widgetRect(w)
    local o = w.c.onScreen
    if not o then return nil end
    local bg = w.panel.bg
    if w.kind == "Bg" or not bg or not (bg.at or bg.c.onScreen) then return w.at or o end
    local b = bg.at or bg.c.onScreen
    if w.place then
        local dy = w.panel.scrolled or 0
        return Rect:New(w.place.left + b.left, w.place.top + b.top - dy, w.place.right + b.left, w.place.bottom + b.top - dy)
    end
    return Rect:New(o.left + b.left, o.top + b.top, o.right + b.left, o.bottom + b.top)
end

local sending = 0
-- (The hidden cheat dialog's part of the engine, and the name of the thing whose script is being told
-- something: that part tells two senders of the same message apart by it. See "the hidden cheat dialog".)
local cheat = { receivers = {} }
function tell(w, ...)
    if type(w.c.onEvent) == "function" then
        local before = cheat.sender
        cheat.sender = w.c.name
        local ok, answer = pcall(w.c.onEvent, ...)
        cheat.sender = before
        if not ok then
            note("an interface event stopped: " .. tostring(answer))
            return nil
        end
        return answer
    end
    return nil
end

-- A thing with a setting of its own (a slider, a button of a set, a checkbox) is asked for it with "load" when
-- its panel comes up; what its script answers, if anything, is the setting.
local function loadSettings(p)
    if krol.feature.thingsLoadedAtMaking then return end  -- (told once, as made: see `Panel`'s making of a thing)
    for i = 1, #p.list do
        local w = p.list[i]
        if w.kind == "Slider" or w.kind == "RadioButton" or w.kind == "CheckBox" then
            local answer = tell(w, "load")
            if answer ~= nil then w.value = answer end
        end
    end
end

