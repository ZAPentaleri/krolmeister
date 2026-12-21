-- Part of the Krolmeister Project (2019-2026).
-- Three Rooms: the game's own Lua, run after everything the editor defines.
-- Anything the editor's forms cannot say goes here: handlers, custom puzzles, a countdown, and so on.

neo.on("intercom_again", function()
    neo.say("intercom", "Still here. Still round the back.")
end)
