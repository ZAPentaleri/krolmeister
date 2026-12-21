-- Part of the Krolmeister Project (2019-2026).
-- The engine's side of the Lua games' script interface, as far as it is written in Lua: the small value
-- types, the records a scene is made of, and what is done with them each frame. Run before any of a
-- game's own scripts. The functions in the table `krol` are the engine's (see luagame.cpp).
--
-- How things behave here follows each engine's original, piece by piece; a piece still open says so in its own words.

local krol = krol
-- `krol.fallback(name, detail)`: a place where the engine meets a form it does not handle and goes on with a default
-- (reported by a build for tests; in every other build it does nothing).
if not krol.fallback then krol.fallback = function() end end
-- (The engine's own Lua tells its types apart by their metatables themselves; the scripts are given names for them, see
-- prelude/89_script_lua.lua.)
local getmetatable = getmetatable
-- (And its sorting is Lua's own: the later games' scripts are given another, see prelude/89_script_lua.lua.)
local table = table

