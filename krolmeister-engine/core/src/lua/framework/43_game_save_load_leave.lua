-- Part of the Krolmeister Project (2019-2026).
-- ── Game's saving, loading and leaving ─────────────────────────────────────────────────────────────────────
-- The games' own saves are Krolmeister's own slots (one set for the game's menus and Krolmeister's), each with a
-- header: whether it is the game's own continue save and a picture of the view (`KrolBoot.noteSaved`).
-- (Lua's own argument error, its words as the original's Lua library makes them.)
function KrolBoot.argError(level, n, call, detail)
    error(string.format(word("game-save", "lua_bad_argument", "bad argument #%d to '%s' (%s)"), n, call, detail), level + 1)
end
-- (Lua's type name of a value as the original holds it: any of the original's own values, a record, a vector, a point
-- and the like (a value whose metatable answers with a registered type name), is "userdata"; nothing given, the Lua
-- library's word for no value (by place; a package made before the packager placed it: Krolmeister's Lua's own, the
-- same words).
function KrolBoot.luaTypeName(v, given)
    if not given then return word("lua-errors", "no_value", "no value") end
    if KrolBoot.isTypeName(getmetatable(v)) then return "userdata" end
    return type(v)
end
local function typeError(level, n, call, want, v, given)
    KrolBoot.argError(level + 1, n, call, string.format(word("game-save", "lua_expected", "%s expected, got %s"), want,
                                                         KrolBoot.luaTypeName(v, given)))
end
KrolBoot.typeError = typeError  -- (also game 28's Rect:LTWH, prelude/03_value_types.lua)
-- (Lua's whole-number check as the originals' Lua library makes it: a number, or a text Lua reads as one, made whole to
-- the nearest, halves to the even one, as their build's conversion rounds; anything else Lua's argument
-- error for the value's place under no name, at the script's place.)
function KrolBoot.luaInt(v, place, call, given)
    local n = tonumber(v)
    if n == nil then
        local _, why = pcall(typeError, -2, place, call or "?", "number", v, given ~= false)
        KrolBoot.scriptError(why)
    end
    local f = math.floor(n)
    local d = n - f
    if d > 0.5 or (d == 0.5 and f % 2 ~= 0) then return f + 1 end
    return f
end
-- (A save that cannot be written ends the original with its message and caption.)
function KrolBoot.saveFailed()
    krol.end_program(word("game-save", "save_failed", "the game could not be saved"), word("game-save", "save_where", ""))
end
-- `KrolBoot.checkedSaveName(t, call)`: the table Save, Load and IsContinue take: one table (else the argument error
-- with the call's own text), `name` a text (missing: the call's text; another kind: the field type error),
-- `useAutotext` and `isContinue` yes-or-noes, yes when absent; other fields passed over. With useAutotext the name is
-- an autotext key, looked up upper-cased, and the file's name that text (a key not found the original's error). Gives
-- the name and isContinue.
local saveTexts = { Save = "save", Load = "load", IsContinue = "is_continue" }
function KrolBoot.checkedSaveName(t, call)
    local which = saveTexts[call] or "save"
    if type(t) ~= "table" then
        KrolBoot.argError(3, 1, call, word("game-save", which .. "_table", "Game:" .. call .. " needs a table"))
    end
    local function flag(k)
        local v = rawget(t, k)
        if v == nil then return true end
        if type(v) ~= "boolean" then error(word("game-save", "field_type", "a field is of the wrong kind"), 4) end
        return v
    end
    local name = rawget(t, "name")
    if name == nil then error(word("game-save", which .. "_name", "Game:" .. call .. " needs a name"), 3) end
    if type(name) ~= "string" then error(word("game-save", "field_type", "a field is of the wrong kind"), 3) end
    local useAutotext, isContinue = flag("useAutotext"), call == "Save" and flag("isContinue") or nil
    if useAutotext then
        local text = Autotext[string.upper(name)]
        if text == nil then error(string.format(word("game-save", "autotext_ref", "no autotext %s"), name), 3) end
        name = tostring(text)
    end
    return name, isContinue
end
-- `KrolBoot.nameAcceptable(name)`: refused when it holds any of the original's forbidden characters, begins with a
-- ".", or is, upper-cased, one of the device names the original lists (games 27 to 32; game 26 has none).
-- (The original's limit on the whole path's length belongs to the player's machine: not kept.)
function KrolBoot.nameAcceptable(name)
    name = tostring(name or "")
    local bad = krol.program_text("game-save", "bad_characters")
    for i = 1, #bad do
        if string.find(name, string.sub(bad, i, i), 1, true) then return false end
    end
    if string.sub(name, 1, 1) == "." then return false end
    local up = string.upper(name)
    for i = 1, 22 do
        local device = krol.program_text("game-save", "device_" .. i)
        if device ~= "" and up == device then return false end
    end
    return true
end
function Save:IsNameAcceptable(name) return KrolBoot.nameAcceptable(name) end
-- (The slot of a name, found without case, as the original's files are on Windows.)
local function slotOf(name)
    if Save:Exists(name) then return name end
    local low = string.lower(tostring(name))
    for _, known in ipairs(KrolBoot.savedGames(true)) do
        if string.lower(known) == low then return known end
    end
    return nil
end
-- Save: the name rule (the original's error); the header noted (isContinue, the picture); every record keeping an
-- OnSave told the name; the game written. At once; needsSave untouched; answers nothing.
rawset(Game, "Save", function(_, t)
    local name, isContinue = KrolBoot.checkedSaveName(t, "Save")
    if not KrolBoot.nameAcceptable(name) then
        error(string.format(word("game-save", "invalid_name", "%s is not a name a game may be saved under"), name), 2)
    end
    KrolBoot.noteSaved(name, isContinue)
    KrolBoot.savePictures[name] = nil
    inner.save(name)
end)
-- Load: nothing while a new game, a load or an exit is asked for; no such save: the original's error line under its
-- place, the original ending at the next frame; else the load at the next frame's first step
-- (see `KrolBoot.loadSavedGame`). Answers nothing.
rawset(Game, "Load", function(_, t)
    local name = KrolBoot.checkedSaveName(t, "Load")
    if KrolBoot.pendingBusy() then return end
    local slot = slotOf(name)
    if slot == nil then
        errorLine(word("game-save", "load_where", "Game:Load"), string.format(word("game-save", "load_missing",
                  "no saved game %s"), name .. krol.program_text("game-save", "save_ending")))
        return
    end
    KrolBoot.pending.load = slot
end)
-- IsContinue: no such save, false; else whether it was kept as the game's own.
rawset(Game, "IsContinue", function(_, t)
    local name = KrolBoot.checkedSaveName(t, "IsContinue")
    local slot = slotOf(name)
    return slot ~= nil and inner.savedOwn(slot)
end)
-- SaveExists(name): a text (Lua's own error else), no autotext; whether that save exists, without case.
rawset(Game, "SaveExists", function(_, ...)
    local name = ...
    if type(name) ~= "string" then typeError(2, 1, "SaveExists", "string", name, select("#", ...) > 0) end
    return slotOf(name) ~= nil
end)
-- AllSaves(): every save, newest first, the continue saves among them, each name cut at its first ".".
rawset(Game, "AllSaves", function()
    local out = {}
    for i, name in ipairs(KrolBoot.savedGames(true)) do out[i] = (string.gsub(name, "%..*$", "")) end
    return out
end)
-- Exit(): asked for unless a new game, a load or an exit is; at the next frame's first step the tear-down, then the
-- original leaves. Nothing is saved.
rawset(Game, "Exit", function()
    if not KrolBoot.pendingBusy() then KrolBoot.pending.exit = true end
end)
-- SetWindowed(b): a yes or no (Lua's own error else); when it differs from the present mode the platform is asked for
-- a window or the full screen (`isWindowed`, below).
rawset(Game, "SetWindowed", function(_, ...)
    local b = ...
    if type(b) ~= "boolean" then typeError(2, 1, "SetWindowed", "boolean", b, select("#", ...) > 0) end
    local now = krol.window_mode and krol.window_mode() == 2
    if b ~= now and krol.window_mode_choose then krol.window_mode_choose(b and 2 or 1) end
end)
-- ShowLink(ref [, direct]): a text (Lua's own error else); the link, see `KrolBoot.showLink` (games 30 to 32: `ref`
-- itself when a third value is true).
rawset(Game, "ShowLink", function(_, ...)
    local ref, direct = ...
    if type(ref) ~= "string" then typeError(2, 1, "ShowLink", "string", ref, select("#", ...) > 0) end
    local opened = KrolBoot.showLink(ref, krol.feature.showLinkDirect and direct, 2)
    return opened
end)
-- needsSave: every write to the game's kept things marks it (not the attic); the end of every start-up clears it, a
-- save does not.
KrolBoot.needsSave = false
do
    local rawData = Save.Data
    function Save:Data(name, value)
        KrolBoot.needsSave = true
        return rawData(self, name, value)
    end
end
-- Krolmeister's own menu saves and loads through the same calls, and asks for a new game as the game's own does.
do
    function KrolBoot.saveNamed(name)
        name = tostring(name or "")
        if name == "" or not KrolBoot.nameAcceptable(name) then return false end
        Game:Save({ name = name, useAutotext = false, isContinue = false })
        return true
    end
    function KrolBoot.loadNamed(name)
        Game:Load({ name = tostring(name or ""), useAutotext = false })
        return true
    end
    function KrolBoot.newGame()
        Game:New()
    end
end

-- The interface's elements for the modern view (DD-036; see KrolBoot.uiElements in prelude/83_modern_view_elements.lua): games 26 to 32 build
-- their interface from records in the interface's own stream, each part of it registering an alias by which the rest
-- sends to it (the same names in all seven games' interface scripts). Each part is reported by its role, its state the
-- records' own: shown and enabled as the scripts set them, open while the stream it runs is running.
do
    local function record(name)
        local h = holderOf(name)
        if h == nil or h.u == nil then return nil end
        return h.u, krol.backing(h.u)
    end
    local function live(r)
        return r ~= nil and r.localEnabled ~= false and r.localVisible ~= false and r.localPaused ~= true and not r.done
    end
    local function running(name) return Scene:IsStreamRunning(name) end
    function KrolBoot.inventoryCarries(name)
        local key = string.upper(tostring(name or ""))
        for _, n in ipairs(KrolBoot.inventory.held) do
            if n == key then return true end
        end
        return false
    end
    function KrolBoot.recordUiElements()
        local out = {}
        -- The frame: the menu's button is the frame's own (its Escape key the same), live while the frame is; news
        -- while the frame flashes it (the menu's, from game 27, and the awards', from game 28).
        local _, frame = record("UIFrame")
        local _, flash = record("MenuButton")
        local _, award = record("AwardMenuButton")
        out[#out + 1] = { role = "menu", kind = "button", action = 0, shown = live(frame), enabled = frame ~= nil and frame.enabled ~= false,
                          open = KrolBoot.modernMenu == true or running("MainMenuPopup"), news = live(flash) or live(award) }
        -- The phone's button, pressed as a click on it.
        local cell, cr = record("CellButton")
        if cr then
            out[#out + 1] = { role = "phone", kind = "button", action = 3, shown = live(cr), enabled = cr.enabled ~= false,
                              open = running("CellphoneStream"),
                              pressNow = function()
                                  ui.holderHooks.Button(cell, cr, "leftDown")
                                  ui.holderHooks.Button(cell, cr, "leftUp")
                              end }
        end
        -- The inventory: a strip of the frame, always there with it.
        local _, inv = record("InventoryUI")
        if inv then out[#out + 1] = { role = "inventory", kind = "bar", action = 1, shown = live(inv), enabled = inv.enabled ~= false } end
        -- The journal (from game 30 the notes) and the task list: one pane of the frame, either page shown. Each has
        -- its tab and its resize button on the pane; a press is the click on whichever of the two the pane takes now:
        -- the tab while the other page is shown (it shows this page), the resize button while this page is (it opens or
        -- shuts the pane), each raising the pane's own event as its click does (games 26 to 29 the "JT" actor's,
        -- ShowJournal / ResizeJournal; 30 to 32 the "NT" actor's, ShowNotes / ResizeNotes; the task list's ShowTasklist
        -- / ResizeTasklist in both). Open while its page is shown and the pane is up.
        local _, journal = record("JournalUI")
        local notes = journal == nil
        if notes then _, journal = record("NotesUI") end
        local _, tasks = record("TasklistUI")
        local pane, paneR = record(notes and "NotesTasklist" or "JournalTasklist")
        local paneUp = KrolBoot.paneUp(pane)
        local actor, page = notes and "NT" or "JT", notes and "Notes" or "Journal"
        local function raise(event)
            local env = paneR and paneR.krolStreamMadeIn and paneR.krolStreamMadeIn.globals
            local events = type(env) == "table" and env.EventManager or nil
            if events ~= nil then events:Raise(actor, event) end
        end
        local paneLive = live(frame) and (live(journal) or live(tasks))
        if journal then
            out[#out + 1] = { role = "journal", kind = "button", action = 2, shown = live(frame), enabled = paneLive, open = live(journal) and paneUp,
                              pressNow = function() raise((live(journal) and "Resize" or "Show") .. page) end }
            out[#out + 1] = { role = "journal", kind = "dialog", action = -1, shown = live(journal), open = live(journal) }
        end
        if tasks then
            out[#out + 1] = { role = "tasks", kind = "button", action = 17, shown = live(frame), enabled = paneLive, open = live(tasks) and paneUp,
                              pressNow = function() raise((live(tasks) and "Resize" or "Show") .. "Tasklist") end }
            out[#out + 1] = { role = "tasks", kind = "dialog", action = -1, shown = live(tasks), open = live(tasks) }
        end
        -- The hints (from game 27): their close-up stream.
        if record("HintUI") then out[#out + 1] = { role = "hint", kind = "dialog", action = -1, shown = running("HintCloseUpStream"), open = running("HintCloseUpStream") } end
        -- A puzzle's own help button, shown while the puzzle shows it, pressed as a click on it (its text shown or
        -- hidden); and its text, a dialog shown while it is.
        local _, helper = record("UIHelpHandler")
        if helper then
            local b, t = helper.Button, helper.Text
            local br = type(b) == "userdata" and krol.backing(b) or nil
            local tr = type(t) == "userdata" and krol.backing(t) or nil
            out[#out + 1] = { role = "puzzle-help", kind = "button", action = KrolBoot.uiAction("puzzlehelp", "puzzle-help"), shown = live(br),
                              enabled = br ~= nil and br.enabled ~= false, open = live(tr),
                              pressNow = br and function()
                                  ui.holderHooks.Button(b, br, "leftDown")
                                  ui.holderHooks.Button(b, br, "leftUp")
                              end or nil }
            out[#out + 1] = { role = "puzzle-help", kind = "dialog", action = -1, shown = live(tr), open = live(tr) }
        end
        -- The progress bar (from game 27): shown while its handler draws it (its transformer's alpha, 1 from its "Init"
        -- to its "DeInit"); its value the filled share as the handler last drew it, 0 to 100 (the fill's width over the
        -- bar's).
        local pu, progress = record("UIProgressBarHandler")
        if progress then
            local shown, value = false, ""
            pcall(function()
                shown = live(progress) and (tonumber(pu.Xformer.animator[1].a) or 0) > 0
                local init = pu.watchdog.initData
                local dest, fill = init and init.dest, pu.fillOVL.onScreen
                local whole = dest and (dest.right - dest.left) or 0
                if whole > 0 and fill then value = tostring(math.floor(100 * (fill.right - fill.left) / whole + 0.5)) end
            end)
            out[#out + 1] = { role = "progress", kind = "counter", action = -1, shown = shown, value = value }
        end
        return out
    end
    -- Whether the journal's (notes') and task list's pane is up: its transformer moved off its shut place.
    function KrolBoot.paneUp(pane)
        if pane == nil then return false end
        local ok, up = pcall(function()
            local t, shut = pane.animator[1].t, pane.collapsed
            return (tonumber(t.y) or 0) < (tonumber(shut.y) or 0) - 0.5
        end)
        return ok and up == true
    end
    -- The modern view's scene-only view (as games 22 to 25 and 01R's, see screenNow in prelude/83_modern_view_elements.lua): "game" while the
    -- frame is up and nothing of the interface reaches from it into the scene's part (the conversation's box, the pane
    -- opened, the phone's, the hints' close-up, the menu's pop-up: each crosses the frame's edge or covers the whole;
    -- as the scripts lay them out: the phone's picture runs down into the frame (games 26 to 30's to 655, 31's and 32's
    -- to 694, the frame's top 642) and its scenes' sink spans the whole screen; the hints' close-up (games 27 to 32)
    -- darkens the whole screen); otherwise "other", the whole screen as the game draws it.
    function KrolBoot.screenNow()
        local _, frame = record("UIFrame")
        if not live(frame) then return "other" end
        local _, convo = record("ConvoUI")
        if live(convo) then return "other" end
        for _, name in ipairs({ "MainMenuPopup", "CellphoneStream", "HintCloseUpStream" }) do
            if running(name) then return "other" end
        end
        local pane = record("JournalTasklist")
        if pane == nil then pane = record("NotesTasklist") end
        if KrolBoot.paneUp(pane) then return "other" end
        return "game"
    end
    -- The caption the frame shows (its CC text, marked as the game marks it), for the modern view, which draws it; nil
    -- while the CC record or its text is not shown (hidden with the frame, as through the films), when no caption is
    -- drawn whatever text it holds.
    function KrolBoot.captionText()
        local _, cc = record("CC")
        local env = cc and cc.krolStreamMadeIn and cc.krolStreamMadeIn.globals
        local text = type(env) == "table" and env.CCtextTXT or nil
        if text == nil or cc.visible == false then return nil end
        local tr = type(text) == "userdata" and krol.backing(text) or nil
        if tr ~= nil and tr.visible == false then return nil end
        local ok, words = pcall(function() return text.text end)
        return ok and type(words) == "string" and words or nil
    end
    -- The conversation's box (its handler, alias "ConvoHandler"): the line it shows and the replies' texts, while its
    -- interface record ("ConvoUI") is live; nil when it is not. For the captions' facts (KrolBoot.captions).
    function KrolBoot.conversationNow()
        local _, ui = record("ConvoUI")
        if not live(ui) then return nil end
        local u = record("ConvoHandler")
        if u == nil then return nil end
        local ok, line, replies = pcall(function()
            local said = {}
            local list, n = u.Responses, tonumber(u.activeResponses) or 0
            for i = 1, n do
                local t = type(list) == "table" and list[i] and list[i].button and list[i].button.text and list[i].button.text.text
                if type(t) == "string" and t ~= "" then said[#said + 1] = t end
            end
            return u.ConvoText and u.ConvoText.text, said
        end)
        if not ok then return nil end
        return type(line) == "string" and line or "", replies or {}
    end
    -- Whether the phone is up (its stream running), for a conversation's line to be a call's.
    function KrolBoot.phoneUp() return running("CellphoneStream") end
    -- The captions of sound records (games 26 to 32, as in game 26): a sound record whose `useCC` is not
    -- false (it is true unless set), as its sound begins, sends the interface's caption handler (alias "CC")
    -- "SetIfExists" with the sound's name, as itself; as it stops, ends or goes, "Clear". The handler's script looks
    -- the name up in the text table and shows it, and clears only what its sender put up. The sound's record is kept as
    -- the caption's owner for the captions' facts while its words are up. (Games 27 to 32 by the same names.)
    function KrolBoot.soundCaption(r, action, name)
        if action == "SetIfExists" then
            KrolBoot.captionOwner, KrolBoot.captionWords = r, type(Autotext) == "table" and Autotext[name] or nil
            Hub.deliver(r.uniqueAlias, "CC", "SetIfExists", name)
        else
            Hub.deliver(r.uniqueAlias, "CC", "Clear")
            if KrolBoot.captionOwner == r then KrolBoot.captionOwner, KrolBoot.captionWords = nil, nil end
        end
    end
end

