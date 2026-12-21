-- Part of the Krolmeister Project (2019-2026).
-- ── the game's text, typefaces and text colors ────────────────────────────
-- The game's text by name, its typefaces by number and its text colors by number, as its scripts give them at the
-- start.
-- (One entry the original gives itself: "newline", which game 23's conversations put between lines they join and no
-- script of the game sets: the text markup that starts a new line, "<n>", in every Lua game: games 22 to 25 and 01R,
-- games 19, 20 and 21, the two Dossier games and games 26 to 32.)
Autotext = { newline = "<n>" }
-- (A name is found whatever its capitals, as the original's text table looks names up (game 22): game 23's
-- conversations ask for "SML00b_SFX" where its table has "SML00b_sfx", and its captions show.)
local autotextByLower = {}
setmetatable(Autotext, { __index = function(_, k)
    if type(k) == "string" then return autotextByLower[string.lower(k)] end
end })
-- (Games 31 and 32: SafeGet, a text by name found as an index finds it, or for a name the table lacks the
-- original's line naming it; this project's words stand in where the package lacks that line.)
if krol.feature.autotextSafeGet then
    function Autotext.SafeGet(_, name)
        local v = Autotext[name]
        if v ~= nil then return v end
        return string.format(KrolBoot.programWord("text", "safe_get_missing", "no text named '%s'"), tostring(name))
    end
end
AutotextInit = {}
function AutotextInit:Create(t)
    for k, v in pairs(t or {}) do
        Autotext[k] = v
        if type(k) == "string" then autotextByLower[string.lower(k)] = v end
    end
end
local fonts = {}
FontsInit = {}
function FontsInit:Create(t) for k, v in pairs(t or {}) do fonts[k] = v end end
-- (Games 22 to 25 and 01R: the text size the player chooses in the options, a hundredth of the number the options send
-- to "Engine_Font" (100 or 127), enlarges the fonts the font table marks `scale`, and only those: conversations and the
-- journal's entries grow, the interface's labels do not. The original keeps the choice as `FontScale` in its settings,
-- 1000 when none is kept.)
KrolBoot.textScale = 1
-- (The games that take Engine_Font and grow the fonts marked `scale`: games 22 to 25 and 01R, 19, 20 and the first
-- Dossier game, whose interface sends no Engine_Font.)
-- (In each game's interface: a font marked `scale` takes its written height times the text size, cut
-- toward zero to a whole number. Games 23, 24, 25 and 01R keep the text size as a single-precision number; 19, 20,
-- 21, 22, D01 and D02 as a double.)
function KrolBoot.fontSize(f, default)
    local size = tonumber(f and f.size) or default or 14
    if krol.feature.fontScaleBySize and type(f) == "table" and f.scale == true then
        local scale = KrolBoot.textScale
        if krol.feature.textSizeSingle then scale = krol.single(scale) end
        local tall = size * scale
        size = tall < 0 and math.ceil(tall) or math.floor(tall)
    end
    return size
end
-- (Typeface files of the game's own: the engine has stand-ins only, so the list is not used.)
function FontsInit:CustomFonts() end
local colors = {}
ColorsInit = {}
function ColorsInit:Create(t) for k, v in pairs(t or {}) do colors[k] = v end end

