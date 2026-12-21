-- Part of the Krolmeister Project (2019-2026).
-- ── the game's settings ───────────────────────────────────────────────────
-- The game's settings the scripts read and write. (The starting values, as in each engine: a new game is begun as a
-- junior detective unless the menu says otherwise, conversations are not hurried, the clock shows 12 hours; games 26
-- to 32 hold none of them.)
Game = { difficulty = "junior", cheatMode = false, fastConvo = false, hourFormat = 12, loadName = "" }
-- (Games 22 to 25 and 01R, as the original's `Game` answers: no clock format of its own; `loadName` only while a game
-- is being loaded; `time` the play time, a new table of whole days, hours and minutes, the seconds with their fraction,
-- and all of it in seconds.)
if krol.feature.gamePlayTimeTable then
    Game.hourFormat, Game.loadName = nil, nil
    -- (Games 23, 24 and 25: a clock format, 24 only where the settings file asks for it by hand, else 12. Games 22 and
    -- 01R have none.)
    if krol.feature.gameHourFormat then Game.hourFormat = 12 end
    setmetatable(Game, { __index = function(_, k)
        if k ~= "time" then return nil end
        local ms = flow and flow.playMs or 0
        local s = ms / 1000
        return { days = math.floor(s / 86400), hours = math.floor(s / 3600) % 24, minutes = math.floor(s / 60) % 60,
                 seconds = s % 60, totalSeconds = s }
    end })
end
-- A link the game opens (`Game:ShowLink`, game 25 here and games 26 to 32 in the framework): the text table's entry
-- under the name in capitals (or, `direct`, the name itself), opened by the platform's own way of opening a link
-- (`krol.open_link`; where the platform cannot know, as in the browser, a link handed on counts as opened; with none,
-- false, and the game shows its own "cannot connect" picture), answering whether it opened; a name the table lacks is
-- the game's error, raised at `level` above the caller. Game 25's scrapbook opens its web links so.
function KrolBoot.showLink(ref, direct, level)
    local link = ref
    if not direct then
        link = Autotext[string.upper(ref)]
        if link == nil then
            error(string.format(KrolBoot.programWord("game-save", "link_autotext", "no autotext %s"), ref), level + 1)
        end
    end
    if krol.open_link then return krol.open_link(tostring(link)) == true end
    return false
end
if krol.feature.gameShowLink then
    rawset(Game, "ShowLink", function(_, ref)
        if type(ref) ~= "string" then
            error(string.format("bad argument #1 to 'ShowLink' (string expected, got %s)", ref == nil and "no value" or type(ref)), 2)
        end
        local opened = KrolBoot.showLink(ref, false, 2)
        return opened
    end)
end
-- (Games 19, 20 and 21: no clock format and no fast conversations among the settings the scripts see (the original's
-- own switch for those is not one of them: see `KrolBoot.fastConvo`), and in game 19 no cheat mode either; difficulty
-- starts junior.)
if krol.feature.gameNoClockOrFastTalk then
    Game.hourFormat, Game.fastConvo = nil, nil
    if krol.feature.gameNoCheatMode then Game.cheatMode = nil end
end
-- (From game 25 on, the place is the game's, `Game.environment`, as game 23's was the streams'. A scene may ask for it
-- while it is being made, its tunnel's ladder so: the place its summary names is then the answer, as the summary has
-- been made. Games 19, 20, 21 and the Dossier games have no `Game.environment` (their place is `Streams.environment`
-- alone: games 19, 20 and 21 and the second Dossier game raise their Game error below). Games 26 to 32: one place for
-- the whole game, which the loading of a scene sets once its script has made the scene and its summary, for the stream
-- named MAIN only (the main stream), when unlike the one kept (see `KrolBoot.sceneBegun`); a scene being made still
-- reads the place before. The first Dossier game's Game asked a name it lacks is reached by none of its scripts.)
setmetatable(Game, { __index = function(_, k)
    if k == "environment" and krol.feature.gamePlaceFromSummary then return KrolBoot.mainEnvironment() end
    if k == "environment" and krol.feature.gamePlaceWholeGame then return mainStream.sceneEnvironment or "" end
    if k == "environment" then
        for i = 1, #(mainStream.records or {}) do
            local r = krol.backing(mainStream.records[i])
            if r.kind == "Summary" then
                if type(r.env) == "string" and r.env ~= "" then return r.env end
                break
            end
        end
        return mainStream.environment or ""
    end
end })
-- (The second Dossier game, as the original's `Game` answers: three fields only. `difficulty` the word "senior" or
-- "junior", junior at the start and on a new game, any other word set an error; `time` the play time, a new table as
-- games 22 to 25 and 01R's; `cheatMode` whether the cheat mode is on, read only. Any other name read or set is an
-- error. The errors' words are the game's, from the package; what fills their first blank is taken as the field's or
-- the table's name.) (Games 19, 20 and 21 the same; game 19's has no `cheatMode`; their play
-- time counted as games 22 to 25 and 01R's.)
if krol.feature.gameStrictFields then
    KrolBoot.difficulty = "junior"
    local function words(name, fallback)
        local w = krol.program_text("game-errors", name)
        return (w ~= nil and w ~= "") and w or fallback
    end
    local function noField(k) error(string.format(words("no_field", "%s has no field %s"), "Game", tostring(k)), 3) end
    Game = setmetatable({}, {
        __index = function(_, k)
            if k == "difficulty" then return KrolBoot.difficulty end
            if k == "cheatMode" and not krol.feature.gameNoCheatMode then return cheat.mode == true end
            if k == "time" then
                local s = (flow and flow.playMs or 0) / 1000
                return { days = math.floor(s / 86400), hours = math.floor(s / 3600) % 24, minutes = math.floor(s / 60) % 60,
                         seconds = s % 60, totalSeconds = s }
            end
            noField(k)
        end,
        __newindex = function(_, k, v)
            if k ~= "difficulty" then noField(k) end
            if v ~= "senior" and v ~= "junior" then
                error(string.format(words("difficulty", "%s must be senior or junior"), "difficulty"), 2)
            end
            KrolBoot.difficulty = v
        end })
end

