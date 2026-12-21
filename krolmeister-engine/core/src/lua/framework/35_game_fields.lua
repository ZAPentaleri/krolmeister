-- Part of the Krolmeister Project (2019-2026).
-- ── Game's other fields ────────────────────────────────────────────────────────────────────────────────────
-- `Game.restarts` (games 26 to 32): 0 at the original's start, one more at each new game (`Game:New`, below); a load
-- leaves it, and it is not saved. Games 29 to 32: `Game.time`, the whole seconds played, and `accurateTime`, those with
-- the fraction gathered toward the next; each frame's time is taken unless it is more than twice the frame before's
-- (then that frame's taken again), the frame before's being 0 at the original's start, so the first frame adds nothing;
-- a load sets the seconds from the save and the fraction to 0, a new game both to 0. `debugMode` the hidden DebugOutput
-- setting (off, as the shipped settings' 0); `ToClipboard(s)` puts the text on the platform's clipboard; games 30 to 32
-- `exeName`, the original's program file's name, from the package, with the original's own ending. (The seconds are
-- kept under this project's key in Krolmeister's own save, a storage matter.) A script's setting of any of these is
-- Game's setter's error (above).
KrolBoot.gameClock = { restarts = 0, time = 0, fraction = 0, rawBefore = 0, dt = 0 }
do
    local clock = KrolBoot.gameClock
    if krol.feature.gameClock then
        rawset(Game, "ToClipboard", function(_, s) krol.clipboard_copy(tostring(s or "")) end)
        function KrolBoot.gameClockTick(ms)
            local raw = (ms or 0) / 1000
            if raw < 2 * clock.rawBefore then clock.dt = raw end
            clock.rawBefore = raw
            clock.fraction = clock.fraction + clock.dt
            local whole = math.floor(clock.fraction)
            clock.time, clock.fraction = clock.time + whole, clock.fraction - whole
        end
    end
    local was = rawmeta(Game)
    local before = was and was.__index
    local flags = KrolBoot.gameFlags
    setmetatable(Game, { __newindex = function(_, k, v)
        if flags[k] ~= nil then
            flags[k] = v and true or false
            return
        end
        error(string.format(word("game", "set_field", "field %s cannot be set on Game"), tostring(k)), 2)
    end, __index = function(t, k)
        if flags[k] ~= nil then return flags[k] end
        if k == "restarts" then return clock.restarts end
        -- (The game's change mark and whether the display is a window: see Game's saving calls, below.)
        if k == "needsSave" then return KrolBoot.needsSave == true end
        if k == "isWindowed" then return krol.window_mode ~= nil and krol.window_mode() == 2 end
        -- (Games 28 to 32: the cheat menu's closest script name, see `KrolBoot.scriptFilter` below.)
        if k == "closestFilteredMatch" and krol.feature.scriptNameFilter then return KrolBoot.scriptFilter.closest + 1 end
        if krol.feature.gameClock then
            if k == "time" then return clock.time end
            if k == "accurateTime" then return clock.time + clock.fraction end
            -- (Game's getter answers the DebugOutput word for debugMode, in games 29 to 32.
            -- Off unless the hidden setting is on.)
            if k == "debugMode" then return krol.debug_output ~= nil and krol.debug_output() == true end
            -- (Games 30 to 32: isSidecar, the developer harness's switch; here the harness is never begun (a
            -- stub), so no.)
            if k == "isSidecar" and krol.feature.gameIsSidecar then return false end
            if k == "exeName" and krol.feature.gameExeName then
                local file = krol.program_file() or ""
                return (string.gsub(file, "%.[^.]*$", "")) .. krol.program_text("game", "exe_ending")
            end
        end
        if type(before) == "function" then return before(t, k) end
        if type(before) == "table" then return before[k] end
    end })
end

