-- Part of the Krolmeister Project (2019-2026).
-- ── the music of a place ──────────────────────────────────────────────────
-- Every scene's summary names the place it belongs to, and the boot script gives each place a list of pieces of music
-- (the first Dossier game and game 19; see `call` for the other engines). As the original does: when a scene begins, a
-- piece is chosen by chance from its place's list; if that very piece is the one playing, nothing is done; otherwise
-- what plays on the theme channel is stopped and the piece is begun there, at 85 in 100, to go round and round without
-- end. A piece the game has not got leaves the channel stopped, so such a place is silent. A scene that names no place,
-- or a place with no list, changes nothing. The piece is not changed while a scene lasts, unless the scene's summary
-- asks for that ("loopTheme": once the channel has fallen silent, and after so many seconds if a number is given, a
-- piece is chosen afresh); no scene of the first Dossier game asks.
-- The rooms' own scripts play no music at all: without this the rooms are silent but for voices and effects.
-- (The chance is the engine's own, the same every sitting, so that a run gone again hears the same.)
do
    local nowPlaying = nil
    local seed = 20261013
    local function chance(n)
        seed = (seed * 1103515245 + 12345) % 2147483648
        return math.floor(seed / 65536) % n + 1
    end
    local function channel() return SoundChannel.Theme.number end
    -- A name's entry in the boot script's place table and its list of pieces (nil, nil for a name not listed). (Game
    -- 19: its medley lookup takes the name in capitals, so a place is found whatever capitals a scene's summary or a
    -- record gives it; "MAP_Bog" finds "MAP_BOG". The first Dossier game: by the name as given.)
    local function medleyOf(name)
        local known = KrolBoot.places[name]
        if known == nil and krol.feature.medleyNamesNoCase and type(name) == "string" then
            local wanted = string.upper(name)
            for key, place in pairs(KrolBoot.places) do
                if type(key) == "string" and string.upper(key) == wanted then
                    known = place
                    break
                end
            end
        end
        local medley = type(known) == "table" and known.medley or nil
        if type(medley) == "string" then medley = { medley } end
        return known, medley
    end
    -- (Game 19: a sound record's start passes the name it picked through the same medley lookup as a place's music
    -- before it plays it and looks up its caption: a name the place table does not list is played as given; a listed
    -- place's list gives a piece by chance, and that is played and captioned; a listed place with no pieces gives the
    -- game's stand-in name, which names no sound, so nothing is played or captioned (nil here). No record of game 19
    -- names a place, so its records play as given.)
    function KrolBoot.medleyPiece(name)
        if type(name) ~= "string" or name == "" then return name end
        local known, medley = medleyOf(name)
        if type(known) ~= "table" then return name end
        if type(medley) ~= "table" or #medley == 0 then return nil end
        return medley[chance(#medley)]
    end
    local function call(place)
        if type(place) ~= "string" or place == "" then return end
        -- (Only the first Dossier game and game 19 choose a place's music: their place tables carry the list of pieces,
        -- and an unlisted place is taken as a piece's own name (the first Dossier game stops the theme channel before
        -- it looks for the piece). Games 22 to 25 and 01R and games 20, 21 and D02 (games 20, 21 and the
        -- second Dossier game) take a place's name and its scenes only, and choose no music at a change of place,
        -- listed or not: their scripts' own theme managers do.)
        if not krol.feature.placeChoosesMusic then return end
        local known, medley = medleyOf(place)
        -- (A place the boot script lists with no list of pieces changes nothing, as said above: game 22's places, its
        -- sound scenes' alone, are such places.)
        if type(known) == "table" and medley == nil then return end
        local piece = place  -- (a place the boot script does not list is taken as a piece's own name)
        if type(medley) == "table" then
            if #medley == 0 then return end
            piece = medley[chance(#medley)]
        end
        if type(piece) ~= "string" or piece == "" then return end
        if nowPlaying ~= nil and string.lower(nowPlaying) == string.lower(piece) and krol.sound_playing(channel()) then return end
        krol.sound_stop(channel())
        nowPlaying = nil
        if string.lower(piece) == "silence" then return end
        if krol.sound_play(channel(), piece, true, 0.85) then nowPlaying = piece end
    end
    -- (The place streams of games 19, 20, 21 and the two Dossier games: see `KrolBoot.sceneBegun`.)
    if krol.feature.placeEnterLeaveStreams then
        local function begin(name, scene)
            local running = streamNamed(name)
            if running ~= nil and not running.ended then return end
            Scene:BeginStream({ stream = name, scene = scene, frame = 0, ends = "manual" })
        end
        local function named(v) return type(v) == "string" and v ~= "" end
        function KrolBoot.placeStreams(left, entered)
            local was = left ~= "" and KrolBoot.places[left] or nil
            if type(was) == "table" then
                Scene:EndStream(left .. "_Enter_Stream")
                if named(was.onLeaveScene) then begin(left .. "_Leave_Stream", was.onLeaveScene) end
            end
            local now = entered ~= "" and KrolBoot.places[entered] or nil
            if type(now) == "table" and named(now.onEnterScene) then begin(entered .. "_Enter_Stream", now.onEnterScene) end
        end
    end
    -- (When a scene has just been made: its summary is looked for among the stream's records.)
    function KrolBoot.sceneBegun(st)
        -- (Games 22 to 25 and 01R: at the main stream's change of scene the caption showing, whatever
        -- it is, is cleared. Game 19 the same.)
        if krol.feature.sceneChangeClearsCaption and st == mainStream then Autotext.RemoveCC(Autotext) end
        local summary = nil
        for i = 1, #st.records do
            local r = krol.backing(st.records[i])
            -- (The first made: the original will have a scene's summary be the first record of the scene.)
            if r.kind == "Summary" and summary == nil then summary = r end
        end
        if not summary then return end
        st.themeSummary, st.themeSilentAt, st.themeAskedAt = summary, nil, nil
        summary.krolStream = st  -- (a node's picture is shown at its stream's frame)
        -- (Games 22 to 25 and 01R, as the original does: on the main stream, the new scene's place is compared with the
        -- scene before's, and a place unlike it (one naming none included) begins that place's script in "EnvStream",
        -- or ends that stream when the place has none.) (Games 26 to 32 the same step: the place compared without case
        -- with the current one (emptied at every tear-down, `KrolBoot.tearDown`), the stream named by the game's text
        -- (the "streams"/env rule), begun, changed to the place's scene if already running, or ended for "" or a place
        -- with no scene; no piece of music is chosen by the place. The stream is begun in the viewport at z 1 and not
        -- kept with the game, and a change of it replaces one already waiting.)
        local byText = krol.feature.placeStreamByText
        if (krol.feature.placeScriptInEnvStream or byText) and st == mainStream then
            -- (A task line's caption goes with the rest as the main stream changes scene: see above.)
            local env = type(summary.env) == "string" and summary.env or ""
            local changed = env ~= (st.sceneEnvironment or "") or st.sceneEnvironment == nil
            if byText then changed = string.lower(env) ~= string.lower(st.sceneEnvironment or "") end
            if changed then
                local place = env ~= "" and KrolBoot.places[env] or nil
                local script = type(place) == "table" and place.sceneName or nil
                if byText then
                    local w = krol.program_text("streams", "env")
                    local name = (w ~= nil and w ~= "") and w or "EnvStream"
                    if type(script) == "string" and script ~= "" then
                        if Scene:IsStreamRunning(name) then
                            local envStream = streamNamed(name)
                            if envStream.name ~= Scene.streamName then
                                envStream.pending = script
                            else
                                nextScene = script
                            end
                        else
                            Scene:BeginStream({ stream = name, scene = script, z = 1, save = false })
                        end
                    elseif Scene:IsStreamRunning(name) then
                        Scene:EndStream(name)
                    end
                elseif type(script) == "string" and script ~= "" then
                    Scene:BeginStream("EnvStream", script)
                else
                    Scene:EndStream("EnvStream")
                end
            end
            -- (Games 26 to 32: the place kept, which `Game.environment` answers, is replaced only when unlike
            -- it without regard to case, so it keeps its first spelling.)
            if changed or not byText then st.sceneEnvironment = env end
            if env ~= "" then st.environment = env end
            if not byText then call(summary.env) end
            return
        end
        -- (Games 19, 20, 21 and the two Dossier games: as the main stream changes scene, the new scene's place (its
        -- summary's `env`, an empty one included) is compared, capitals counting, with the scene before's (none before
        -- the first scene); when unlike, the place left, if the boot's place table lists it under that name, has its
        -- stream "<place>_Enter_Stream" ended and, when it names an `onLeaveScene`, "<place>_Leave_Stream" begun with
        -- that scene; then the place entered, if listed, has "<place>_Enter_Stream" begun with its `onEnterScene` when
        -- it names one. Each is begun as the original begins its own streams: at the scene's first facing, ending only
        -- when ended, taking no input; a stream of that name already running is left as it is. The places' ambient
        -- sound scripts run so.)
        if KrolBoot.placeStreams and st == mainStream then
            local env = type(summary.env) == "string" and summary.env or ""
            local before = st.sceneEnvironment or ""
            if env ~= before then KrolBoot.placeStreams(before, env) end
            st.sceneEnvironment = env
        end
        -- (A summary naming no place, as a call's or a conversation's does, leaves the stream where it was.)
        if type(summary.env) == "string" and summary.env ~= "" then st.environment = summary.env end
        if not byText then call(summary.env) end
    end
    -- (Every frame: a summary that asks for its piece to be chosen afresh is seen to, about once a second.)
    function KrolBoot.music()
        for k = 1, #streams do
            local st = streams[k]
            local r = st.themeSummary
            local again = r and r.loopTheme
            if again and not (st.paused or st.held) then
                local now = st.time or 0
                if now >= (st.themeAskedAt or -1) + 1 then
                    st.themeAskedAt = now
                    if not krol.sound_playing(channel()) and not st.themeSilentAt then st.themeSilentAt = now end
                    if st.themeSilentAt and st.themeSilentAt + math.abs(tonumber(again) or 0) <= now then
                        st.themeSilentAt = nil
                        call(r.env)
                    end
                end
            end
        end
    end
end

cheat.face = interfaceFace

