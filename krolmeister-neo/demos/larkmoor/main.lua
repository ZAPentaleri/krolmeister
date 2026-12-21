-- Part of the Krolmeister Project (2019-2026). MIT license.
-- The Escape Room at Larkmoor: a NEO demo mystery. Margo Ashby joins the test run of an escape room in a toymaker's
-- house, stays the week, and follows the toymaker's own hundred-year-old trail to his sealed workshop.
--
-- The scripts, in the order they are run:
--   cast.lua     the characters and the items
--   story.lua    the parts of the week, the journal and tasks, the bed between parts, Grandpa's calls, documents,
--                hints, and the settings an owner may change (timers)
--   study.lua    the study, in every part of the week
--   act1.lua     Act 1: the lobby before the room, the room's four locks, the countdown, the debrief
--   house.lua    the rest of the house: lobby, landing, guest room, parlor, archive, kitchen, garden, passage, pantry
--   days.lua     Days 2 and 3: the conversations, the old photographs, the music lock, the dumbwaiter car
--   nights.lua   Nights 1 to 3: the music box at one, and the race: the Clerk's feet and the dumbwaiter
--   finale.lua   the workshop, the lark lock, the confrontation, the epilogue and the case summary
--   achievements.lua  the achievements' own conditions (the manifest lists them, and the credits)
--
-- The game is in English and German: languages/de.json holds the German of every line by its id, and the
-- interface's words (tools/neo_lines.py keeps it up to date with the scripts); languages/en.json and de.json hold the
-- cue times of the test recordings in voices/ (made by make_voices.py).

L = {}

-- (Where the engine has no neo.text, the words as they are, each {name} filled.)
if not neo.text then
    function neo.text(text, values)
        return (tostring(text):gsub("{([%w_]+)}", function(k)
            if values and values[k] ~= nil then return tostring(values[k]) end
        end))
    end
end

neo.include("cast.lua")
neo.include("story.lua")
neo.include("study.lua")
neo.include("act1.lua")
neo.include("house.lua")
neo.include("days.lua")
neo.include("nights.lua")
neo.include("finale.lua")
neo.include("achievements.lua")
