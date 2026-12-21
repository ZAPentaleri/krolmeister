-- Part of the Krolmeister Project (2019-2026).
-- ── the start-up Init classes ─────────────────────────────────────────────────────────────────────────────
-- `FontsBoot:Init{ {name, number, file}, ... }`: each font's script is run, its `FontsInit:Create{ face = { ovl,
-- height, [code] = {x, y, width, height, xoffset, yoffset, xadvance}, ..., kerning = { {first, second, amount}, ... } }
-- }` a typeface of letters cut from a picture, checked as the original checks it. (Kept by number in
-- `KrolBoot.bitmapFonts`; every text is drawn in these faces, see "text in the bitmap faces" below.)
-- After the fonts' script has run (its FontColorsInit comes after FontsBoot), the original's font load checks, as in
-- game 31, each a line of the original's under its caption: a color number outside 0..127; a font number given twice,
-- one outside 0..127, a name given twice; then font 4 and color 0 must be there (`KrolBoot.loadFonts`). Each is the
-- original's error line written during the start-up step: the game's frames then never run (see
-- `KrolBoot.errorLine`).
KrolBoot.bitmapFonts, KrolBoot.fontColors, KrolBoot.fontList = {}, {}, {}
local loadingFont = nil
FontsBoot = {}
function KrolBoot.loadFonts()
    local where = word("font-errors", "load_where", "the fonts")
    local function said(name, standIn, ...) errorLine(where, string.format(word("font-errors", name, standIn), ...)) end
    for k in pairs(KrolBoot.fontColors) do
        if type(k) == "number" and (k < 0 or k > 127) then said("color_range", "font color %i lies outside [%i, %i]", k, 0, 127) end
    end
    local numbers, names = {}, {}
    for _, f in ipairs(KrolBoot.fontList) do
        local n = tonumber(f.number) or 0
        if numbers[n] then said("number_twice", "font number %i is given twice", n) end
        if n < 0 or n > 127 then said("number_range", "font number %i lies outside [%i, %i]", n, 0, 127) end
        if names[f.name] then said("name_twice", "font name %s is given twice", tostring(f.name)) end
        numbers[n], names[f.name] = true, true
    end
    if not numbers[4] then said("default_number", "default font %i is not there", 4) end
    if KrolBoot.fontColors[0] == nil then said("default_color", "default font color %i is not there", 0) end
end
function FontsBoot:Init(list)
    for _, f in ipairs(type(list) == "table" and list or {}) do
        if type(f) ~= "table" or f.name == nil or f.file == nil or f.number == nil then
            raise("font-errors", "fields_missing", "a font needs a name, a file and a number")
        end
        KrolBoot.fontList[#KrolBoot.fontList + 1] = f
    end
    for _, f in ipairs(type(list) == "table" and list or {}) do
        loadingFont = { name = f.name, number = f.number, faces = {} }
        KrolBoot.bitmapFonts[f.number] = loadingFont
        krol.include(f.file, "", ownState())
        loadingFont = nil
    end
end
local letterFields = { "x", "y", "width", "height", "xoffset", "yoffset", "xadvance" }
FontsInit = {}
-- (Every font has its four faces, regular, bold, italic and boldItalic, each checked before any is read: one missing is
-- the original's error naming it.)
local requiredFaces = { "regular", "bold", "italic", "boldItalic" }
function FontsInit:Create(faces)
    local font = loadingFont or { name = "", faces = {} }
    for _, face in ipairs(requiredFaces) do
        if type(faces) ~= "table" or faces[face] == nil then
            raise("font-errors", "no_face", "font %s has no face '%s'", tostring(font.name), face)
        end
    end
    for face, t in pairs(type(faces) == "table" and faces or {}) do
        if type(t) == "table" then
            if t.ovl == nil then raise("font-errors", "no_ovl", "font %s, %s has no picture", tostring(font.name), tostring(face)) end
            if t.height == nil then raise("font-errors", "no_height", "font %s, %s has no height", tostring(font.name), tostring(face)) end
            for code, letter in pairs(t) do
                if type(code) == "number" then
                    for _, field in ipairs(letterFields) do
                        if type(letter) ~= "table" or letter[field] == nil then
                            raise("font-errors", "letter_fields", "font %s, %s, letter %c lacks a field", tostring(font.name), tostring(face), code)
                        end
                    end
                end
            end
            if t.kerning == nil then raise("font-errors", "no_kerning", "font %s, %s has no kerning", tostring(font.name), tostring(face)) end
            for i, pair in ipairs(type(t.kerning) == "table" and t.kerning or {}) do
                if type(pair) ~= "table" or pair.first == nil or pair.second == nil or pair.amount == nil then
                    raise("font-errors", "kern_fields", "font %s, %s, kern pair %i lacks a field", tostring(font.name), tostring(face), i)
                end
            end
            font.faces[face] = t
        end
    end
end
FontColorsInit = {}
function FontColorsInit:Create(t)
    for k, v in pairs(type(t) == "table" and t or {}) do KrolBoot.fontColors[k] = v end
end

