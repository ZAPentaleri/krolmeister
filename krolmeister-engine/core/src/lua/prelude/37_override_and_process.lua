-- Part of the Krolmeister Project (2019-2026).
-- ── the Override and Process records ──────────────────────────────────────
function work.Override(u, r, dt)
    -- (One that has said it is done is not run again until it is reset: a panel's slide from one place to
    -- another ends so, and would otherwise run on past its end.)
    if not KrolBoot.works(r) or r.done then return end
    -- (`started`, a field the original gives every record: true once it has begun. The Dossier game's scene-end script
    -- ends every conversation that is started and not done, which empties the conversation box; with it never set, a
    -- second conversation would find the first one's lines still counted in the box. Games 26 to 32 have no such field:
    -- a script's own `started` stays its own.)
    if KrolBoot.forFramework == nil then r.started = true end
    if r.RunOnce and not r.ranOnce then
        r.ranOnce = true
        r.RunOnce(u)
    end
    -- (It is given the scene's time and the time since the last frame, in seconds; games 26 to 32 the same, the
    -- stream's time and the frame's.) (Games 26 and 27: the stream's frame time is its scene's clock's step, 0.016 s on
    -- the scene's first frame.)
    if r.Run then r.Run(u, Scene.time, krol.feature.clockFirstStepFixed and Scene.elapsedTime or dt / 1000) end
end
-- (Games 30 to 32's Process record. The record starts an outside program in its kind's own start (the file its `file`
-- table names, or `exeName`, with its `arguments`, its window shown or not by `showWindow`), run by the base step on
-- the first frame it is not done and not paused, before its script's RunOnce, and again only after a Reset or
-- ResetInactive (see `workStream`); a program file not there is the error line under the game's caption for the
-- start ("process"/"caption" by place). Each frame, under the Override's gate word for word (not done, the base step,
-- the node's flag), it runs Run(this), told nothing but the record; then, once the started program has ended, the
-- handle is closed, `done` set and OnDone called. A program file not there is the game's error line (its own words),
-- which ends the game. Only the makers' developer harness makes one (Sidecar_Main_SC, from game 30, begun in place
-- of the system streams when the game's command line has the harness's switch word): its button starts the game's own
-- program with the game's switch word, a second copy of the game, and the record's OnDone sets the button back as that
-- copy ends. Here, by DD-038: a record starting the game's own program with the game's switch
-- word begins a new game of this same game from its start (as that copy would, Krolmeister running one game at a time
-- and the harness's stream giving way to it); since the game so started is now the one running, the started program is
-- taken as ended at once: after that frame's Run, `done` is set and OnDone called. Any other program is taken as a file
-- not there (Krolmeister starts no outside program).)
function KrolBoot.kindStart.Process(u, r)
    r.kindBegun = true
    if KrolBoot.forFramework == nil then return end
    local file = type(r.file) == "table" and r.file.name or r.exeName
    local args = tostring(r.arguments or ""):match("^%s*(.-)%s*$")
    -- (The game's own program by its file name, its ending aside: Game.exeName, which the harness names, carries
    -- the file's own ending.)
    local function stem(s) return (string.gsub(string.lower(tostring(s or "")), "%.[^.]*$", "")) end
    local own = krol.program_file and stem(krol.program_file()) or ""
    local switch = krol.program_text("process", "game_switch") or ""
    if switch ~= "" and args == switch and own ~= "" and stem(file) == own then
        r.krolEnded = true
        krol.log("a Process record starts the game's own program: a new game of this game")
        Game:New()
    else
        local words = krol.program_text("process", "exe_missing")
        KrolBoot.errorLine(krol.program_text("process", "caption") or "",
                             string.format(words ~= nil and words ~= "" and words or "no program %s", tostring(file)))
    end
end
function work.Process(u, r, dt)
    if KrolBoot.forFramework == nil or r.done or not KrolBoot.works(r) then return end
    if r.Run then r.Run(u) end
    if r.krolEnded and not r.done then
        r.krolEnded = nil
        r.done = true
        if type(r.OnDone) == "function" then r.OnDone(u) end
    end
end

