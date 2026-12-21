-- Part of the Krolmeister Project (2019-2026).
-- The manager framework of games 26 to 32, run after the prelude (src/lua/prelude/) for those engines only: the
-- start-up scripts and the four system streams, the start-up Init classes, the four scripts every scene's state runs
-- first, the message hub (aliases, Send, Receive), the brain (games 27 to 32), `Message:Send` and `Achievements`
-- (games 28 to 32), and the first values their system scenes read; the records' own fields (alpha, transform and the
-- rest, passed down from parent to child), the animator (games 29 to 32), the interface kinds (sink, hotspot, button,
-- check box, radio button, slider, edit box) with the scene's pointer and key passes, the override's drawing, the
-- overlay combiner and the integer grid, the sound groups, the inventory, Game's clock and other fields, the keys held
-- and the points' rounding, and a new game, as games 26 to 32 have them; a piece still open says so
-- in its own words.
-- (The stages of games 26 to 28 extend the prelude's transformer (`krol.feature.recordStages`).)
-- Every text of the original's own (names, errors, save keys) is read from the package (`krol.program_text`); this
-- project's own words stand in only for a package made before the packager placed them.

local krol = krol
local inner = KrolBoot.forFramework
local streams, mainStream, streamNamed, Methods = inner.streams, inner.mainStream, inner.streamNamed, inner.Methods
local rawmeta = debug.getmetatable
-- (Lua's own table library for the framework's own sorting: the scripts' `table` sorts as the originals do, see
-- prelude/89_script_lua.lua.)
local table = KrolBoot.luaTable or table

-- The original's own text by group and name, or the stand-in given.
local word = KrolBoot.programWord
-- (An error of the original's raised in the script that called, its words formatted as the original formats them.)
local function raise(group, name, standIn, ...)
    error(string.format(word(group, name, standIn), ...), 3)
end

