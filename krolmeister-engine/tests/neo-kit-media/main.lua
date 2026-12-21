-- Part of the Krolmeister Project (2019-2026).
-- A test of the kit's media parts (the structure kind `media`): a witness's tape wound to the moment a car pulls
-- away and judged on Try; the same tape with its parts moved, a later start, other buttons and a winding button that
-- acts while held; the tape scrubbed along its bar; a film of four pictures judged as a cue passes; an equalizer of
-- three bands set by clicking; a radio tuned to a station's frequency.

local function tape(extra)
    local t = { kind = "media", id = "tape", length_ms = 20000, show_cues = true,
        cues = { { at = 12000, id = "car" } },
        captions = { { from = 0, to = 5000, text = "A quiet street." }, { from = 11500, to = 13000, text = "A car pulls away." } } }
    for k, v in pairs(extra or {}) do t[k] = v end
    return t
end

local MOMENT = { { kind = "values", parts = { tape = 12000 }, tolerance = 600 },
    { kind = "values", parts = { tape = "pause" }, name = "mode" } }

local function band(id, label)
    return { id = id, label = label, volume = 50, takes = { { take = "cycle", name = "volume", values = { 0, 25, 50, 75, 100 } } } }
end

neo.scene("room", {
    description = "A test room: panels open media puzzles.",
    color = "night",
    places = {
        { id = "tape", label = "Tape", rect = { 40, 100, 200, 120 }, shape = "panel",
          on_click = function()
              neo.puzzle.make({ id = "tape", title = "Find the moment the car pulls away",
                  structures = { tape() }, check = "try", goals = MOMENT })
          end },
        { id = "tape_moved", label = "Tape (moved)", rect = { 280, 100, 200, 120 }, shape = "panel",
          on_click = function()
              neo.puzzle.make({ id = "tape_moved", title = "The same moment, another deck",
                  structures = { tape({ x = 40, y = 40, w = 480, h = 270, wind_speed = 2, step_ms = 500, scrub = false,
                      controls = { "back", "play", "pause", { does = "wind", hold = true }, "forward" } }) },
                  layout = { tape = { value = 8000, color = "plum" }, ["tape:forward"] = { x = 1100, y = 600, label = "+" } },
                  check = "try", goals = MOMENT })
          end },
        { id = "scrub", label = "Scrub", rect = { 520, 100, 200, 120 }, shape = "panel",
          on_click = function()
              neo.puzzle.make({ id = "scrub", title = "Drag along the tape to the moment",
                  structures = { tape({ snap_ms = 100 }) }, goals = MOMENT })
          end },
        { id = "film", label = "Film", rect = { 760, 100, 200, 120 }, shape = "panel",
          on_click = function()
              neo.puzzle.make({ id = "film", title = "The third picture as the flash goes off",
                  structures = { { kind = "media", id = "film", frames = { "f1", "f2", "f3", "f4" }, frame_ms = 1000,
                      cues = { { at = 2500, id = "flash" } }, controls = { "play", "stop" } } },
                  check = "on:cue:film", goals = { { kind = "values", parts = { film = 3 }, name = "frame" } } })
          end },
        { id = "eq", label = "Equalizer", rect = { 1000, 100, 200, 120 }, shape = "panel",
          on_click = function()
              neo.puzzle.make({ id = "eq", title = "Set the three bands",
                  structures = { { kind = "media", id = "eq", h = 120, autoplay = true, controls = { "play", "pause" },
                      scrub = false, show_time = false,
                      bands = { band("eq:low", "Low"), band("eq:mid", "Mid"), band("eq:high", "High") } } },
                  goals = { { kind = "values", name = "heard", parts = { ["eq:low"] = 25, ["eq:mid"] = 100, ["eq:high"] = 50 } } } })
          end },
        { id = "radio", label = "Radio", rect = { 40, 300, 200, 120 }, shape = "panel",
          on_click = function()
              neo.puzzle.make({ id = "radio", title = "Tune in the station",
                  parts = { { id = "dial", x = 560, y = 520, w = 160, h = 60, color = "steel", value = 88, show = "value",
                      takes = { { take = "cycle", values = { 88, 92, 96, 100, 104 } } } } },
                  structures = { { kind = "media", id = "radio", h = 120, autoplay = true, controls = {}, scrub = false,
                      show_time = false,
                      bands = { { id = "station", label = "Station", tune = { from = "dial", at = 96, width = 8 } } } } },
                  goals = { { kind = "values", name = "heard", parts = { station = 100 } } } })
          end },
    },
})
