-- Part of the Krolmeister Project (2019-2026).
-- ── the journal and the task list (games 22 to 25 and 01R) ─────────────────────────────
-- Each player has a task list and a journal, kept with the saved game. The scripts hand the engine a task (its words'
-- name and the flag that marks it done) and a journal entry (a heading's name and the words' name); the original shows
-- them in the interface's panels. The task list: one checkbox for each of the player's tasks, made in the list's panel
-- from its template, ticked while the task's flag is set. The journal: shown, its list of headings is filled (in the
-- order first written to); a heading chosen shows that heading's own panel with an entry made for each of its lines,
-- newest last. (The panels and messages are the scripts'; each engine has its own journal and task list, games 26 to
-- 32's holding none.) Games 22 to 25 and 01R: a task's box is ticked by the player alone, and the tick
-- holds only when the task's flag is set (or it has none): then the task is done for good; otherwise the tick is taken
-- back. Each box and each journal entry is made under its words' own name: the box when the task is added, the entry
-- when it is written (on the panel named for its heading); the journal's list gets each heading once, when first
-- written to; all are made again when a player is made current (a load included). See `KrolBoot.notes`. (Game 21 as
-- games 22 to 25 and 01R, and games 19 and 20 with the first Dossier game's task list. Games 19 and 20 make the
-- journal's headings and entries as they are written, as games 22 to 25 and 01R do, the headings in the order first
-- written.)
local function notesOf(who)
    kept.KrolNotes = type(kept.KrolNotes) == "table" and kept.KrolNotes or {}
    who = tostring(who or rawget(Player, "name") or "")
    local n = kept.KrolNotes[who]
    if type(n) ~= "table" then
        n = { tasks = {}, journal = {} }
        kept.KrolNotes[who] = n
    end
    return n
end
local taskFlags = {}
local taskTests = {}  -- (from game 24 on: a task's own test of whether it is done, by its text)
local taskEntries = {}  -- the checkboxes made for the player playing, with their flags
local function showTasks()
    for _, entry in ipairs(taskEntries) do UI:DestroyObject(entry.name) end
    taskEntries = {}
    for i, task in ipairs(notesOf().tasks) do
        local name = "KrolTask" .. i
        if UI:CreateObject("TasklistDialog", name, "TasklistEntry", "", false) then
            Message:Send("setText", name, 0, task.text, true)
            taskEntries[#taskEntries + 1] = { name = name, flag = task.flag, text = task.text }
        end
    end
end
local function tickTasks()
    if krol.feature.notesMadeAsWritten then return KrolBoot.notes.tick() end
    if krol.feature.journalMadeAsWritten then KrolBoot.notes.tick(true) end
    -- (After a game is loaded the boxes are made again for its tasks.)
    if #taskEntries ~= #notesOf().tasks then showTasks() end
    for i, entry in ipairs(taskEntries) do
        local w = widgets[string.lower(entry.name)]
        local test = taskTests[tostring(entry.text)]
        -- (The first Dossier game: a box shows the task's own tick, never its flag.)
        if w and krol.feature.taskListOwnTicks then
            local task = notesOf().tasks[i]
            w.value = task and task.done == true or false
        elseif w and test then
            local ok, v = pcall(test)
            w.value = ok and v and true or false
        elseif w and entry.flag then
            w.value = Flags[entry.flag] and true or false
        end
    end
end
KrolBoot.tickTasks = tickTasks
-- (The first Dossier game: a box ticked by the player tells the task list "setValue". An untick is refused, the box
-- ticked again; a tick of a task whose flag is named and not set is refused, the box cleared and one of the player's
-- `taskNoSounds` played; otherwise the task is ticked for good and one of its `taskYesSounds` played. The sounds are
-- played as games 22 to 25 and 01R's are, on channel 29 at 85 with their caption, only while that channel is quiet (see
-- `KrolBoot.taskSound`).)
function KrolBoot.tasklistTicks(verb, a)
    if verb ~= "setValue" then return true end
    local name = cheat.sender
    for i, entry in ipairs(taskEntries) do
        if name and string.lower(entry.name) == string.lower(tostring(name)) then
            local task = notesOf().tasks[i]
            if not task then break end
            if (tonumber(a) or 0) == 0 then
                if task.done then Message:Send("setValue", entry.name, 1) end
            elseif task.flag ~= nil and task.flag ~= "" and not Flags[task.flag] then
                Message:Send("setValue", entry.name, 0)
                KrolBoot.taskSound(false)
            else
                task.done = true
                KrolBoot.taskSound(true)
            end
            break
        end
    end
    return true
end
function Player:LoadTaskFlag(text, flag)
    -- (Games 21 to 25, 01R and the second Dossier game: only a task already added with no flag is given it; nothing is kept for one added
    -- later.)
    if krol.feature.notesMadeAsWritten then
        for _, task in ipairs(notesOf().tasks) do
            if task.text == text and (task.flag == nil or task.flag == "") then task.flag = flag end
        end
        return
    end
    taskFlags[tostring(text)] = flag
end
-- (As the original does from game 24 on: a task is given a function that says whether it is done,
-- when it is added or, for tasks brought back with a saved game, afterward by its text. A function is not kept
-- in a saved game, so the task list's script gives them again each time it starts.)
function Player:LoadTaskCompletion(text, test)
    if type(test) ~= "function" then error("LoadTaskCompletion needs a function for the task", 2) end
    taskTests[tostring(text)] = test
end
function Player:AddTask(text, flag, who)
    if type(flag) == "function" then
        taskTests[tostring(text)] = flag
        flag = nil
    end
    local tasks = notesOf(who).tasks
    for _, task in ipairs(tasks) do
        if task.text == text then return end
    end
    if krol.feature.notesMadeAsWritten then
        tasks[#tasks + 1] = { text = text, flag = flag, done = false }
        if who == nil or tostring(who) == tostring(rawget(Player, "name")) then KrolBoot.notes.box(tasks[#tasks]) end
        return
    end
    tasks[#tasks + 1] = { text = text, flag = flag or taskFlags[tostring(text)] }
    showTasks()
end
function Player:AddJournalEntry(heading, text, who)
    local journal = notesOf(krol.feature.notesMadeAsWritten and who or nil).journal
    for _, entry in ipairs(journal) do
        if entry.heading == heading and entry.text == text then return end
    end
    journal[#journal + 1] = { heading = heading, text = text }
    if krol.feature.notesMadeAsWritten and (who == nil or tostring(who) == tostring(rawget(Player, "name"))) then
        KrolBoot.notes.entry(journal[#journal])
    elseif krol.feature.journalMadeAsWritten then
        KrolBoot.notes.entry(journal[#journal])
    end
end
local journalHeads, journalMade = {}, {}
local function journalMessage(verb, a, b)
    if krol.feature.notesMadeAsWritten or krol.feature.journalMadeAsWritten then return KrolBoot.notes.journal(verb, a) end
    if verb == "show" then
        journalHeads = {}
        local seen = {}
        for _, entry in ipairs(notesOf().journal) do
            if not seen[entry.heading] then
                seen[entry.heading] = true
                journalHeads[#journalHeads + 1] = entry.heading
            end
        end
        Message:Send("collapse", "JournalItems")
        for _, heading in ipairs(journalHeads) do
            Message:Send("addText", "JournalItems", 0, words(heading, true) or tostring(heading))
        end
    elseif verb == "setText" then
        local heading = journalHeads[(tonumber(a) or -1) + 1]
        if heading == nil then return true end
        for _, name in ipairs(journalMade) do UI:DestroyObject(name) end
        journalMade = {}
        for _, h in ipairs(journalHeads) do Message:Send("hide", h) end
        local n = 0
        for _, entry in ipairs(notesOf().journal) do
            if entry.heading == heading then
                n = n + 1
                local name = "KrolJournal" .. n
                if UI:CreateObject(heading, name, "JournalEntry", "", false) then
                    Message:Send("setText", name, 0, entry.text, true)
                    journalMade[#journalMade + 1] = name
                end
            end
        end
        Message:Send("show", heading)
    end
    return true
end
KrolBoot.journalMessage = journalMessage
KrolBoot.showTasks = showTasks
-- Games 22 to 25 and 01R's task list and journal (see the heading above). `made` lists the objects made for the player
-- playing;
-- `heads` the journal's headings in the order first written to; `chosen` the heading chosen last.
KrolBoot.notes = { made = {}, heads = {}, chosen = nil, of = nil }
function KrolBoot.notes.box(task)
    local n = KrolBoot.notes
    local name = tostring(task.text)
    if UI:CreateObject("TasklistDialog", name, "TasklistEntry", "", true) then
        n.made[#n.made + 1] = name
        Message:Send("setText", name, 0, task.text, true)
        if task.done then Message:Send("setValue", name, 1) end
    end
end
function KrolBoot.notes.entry(entry)
    local n = KrolBoot.notes
    local known = false
    for _, h in ipairs(n.heads) do
        if h == entry.heading then known = true end
    end
    if not known then
        n.heads[#n.heads + 1] = entry.heading
        Message:Send("addText", "JournalItems", 0, words(entry.heading, true) or tostring(entry.heading))
    end
    local name = tostring(entry.text)
    -- (The second Dossier game: an entry is made with no, so laid out after those before it rather than first; see
    -- `UI:CreateObject`.)
    if UI:CreateObject(entry.heading, name, "JournalEntry", "", not krol.feature.journalEntriesLaidAfter) then
        n.made[#n.made + 1] = name
        -- (Made empty and its words added, as the original does: the same as its words set.)
        Message:Send("setText", name, 0, words(entry.text, true) or tostring(entry.text))
    end
end
-- (A player made current, a load among them: the interface's own lists are made again from the player's notes.
-- `journalOnly`: games 19 and 20, whose task list is the first Dossier game's.)
function KrolBoot.notes.tick(journalOnly)
    local n = KrolBoot.notes
    local notes = notesOf()
    if n.of == notes then return end
    n.of = notes
    for _, name in ipairs(n.made) do UI:DestroyObject(name) end
    n.made, n.heads, n.chosen = {}, {}, nil
    Message:Send("collapse", "JournalItems")
    if not journalOnly then
        for _, task in ipairs(notes.tasks) do KrolBoot.notes.box(task) end
    end
    for _, entry in ipairs(notes.journal) do KrolBoot.notes.entry(entry) end
end
function KrolBoot.notes.journal(verb, a)
    local n = KrolBoot.notes
    if verb == "show" then
        if n.chosen ~= nil then Message:Send("show", n.chosen) end
    elseif verb == "setText" then
        local heading = n.heads[math.floor(tonumber(a) or -1) + 1]
        if heading == nil then return true end
        n.chosen = heading
        for _, h in ipairs(n.heads) do Message:Send("hide", h) end
        Message:Send("setValue", heading, 0)
        Message:Send("show", heading)
    end
    return true
end
-- A box ticked or cleared by the player: the box tells "setValue", and the engine knows it by the box's name.
function KrolBoot.notes.tasklist(verb, a)
    if verb ~= "setValue" then return true end
    local name = cheat.sender
    if (tonumber(a) or 0) == 0 then
        if name then Message:Send("setValue", name, 1) end
        return true
    end
    for _, task in ipairs(notesOf().tasks) do
        if name and string.lower(tostring(task.text)) == string.lower(name) then
            -- (From game 24 a task may carry a function that says whether it is done, in place of a flag; it is
            -- asked as the flag would be.)
            local test = taskTests[tostring(task.text)]
            local ok, met = true, nil
            if test then ok, met = pcall(test) end
            local unmet = test and not (ok and met) or (not test and task.flag ~= nil and task.flag ~= "" and not Flags[task.flag])
            if unmet then
                Message:Send("setValue", name, 0)
                KrolBoot.taskSound(false)
            else
                task.done = true
                KrolBoot.taskSound(true)
            end
            break
        end
    end
    return true
end
-- (The player's yes or no line for a task ticked, as game 22 plays it: one of the player's list picked at
-- random, played on channel 29 at 0.85 only while that channel is quiet, its caption shown by its name as ShowCC
-- shows one, "NO SOUND" in any capitals meaning none. Nothing takes the caption away when the line ends: it goes
-- when the task list is hidden while it is still the one shown, when a later caption takes its place, on HideCC, or
-- as the main stream changes scene.)
function KrolBoot.taskSound(yes)
    local player = type(KrolBoot.player) == "table" and KrolBoot.player or {}
    local list = player[yes and "taskYesSounds" or "taskNoSounds"]
    if type(list) ~= "table" or #list == 0 then return end
    -- (Games 22 to 25 and 01R, and the first Dossier game: the yes line and the no line are each a sound list of the
    -- task list's own, both on channel 29 at 85, with their caption; one is begun only while that channel is quiet,
    -- whichever line plays on it.)
    if krol.sound_playing(29) then return end
    local name = tostring(list[math.random(#list)])
    if string.upper(name) == "NO SOUND" or not krol.sound_play(29, name, false, 0.85) then return end
    local text = Autotext[name]
    if type(text) ~= "string" and not krol.feature.taskSoundOwnsChannelUncaptioned then return end
    local owner = { script = krol.feature.taskCaptionIsScripts or nil }
    if not krol.feature.taskCaptionIsScripts then
        owner.channel = { number = 29 }
        channelOwner[29] = owner
    end
    if type(text) ~= "string" then return end
    caption.count = caption.count + 1
    -- (The caption is set with a number of its own and no channel: a sound record's ending does not touch it.)
    owner.captionNumber = caption.count
    caption.owner = owner
    KrolBoot.taskCaption = owner
    Message:Send("setText", "CCText", 0, text, false)
end

