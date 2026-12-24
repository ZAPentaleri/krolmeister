-- Part of the Krolmeister Project (2019-2026).
-- ── the picture trees ────────────────────────────────────────────────────────────────────────────────────────
-- A picture is found by its tree and name: the package's for "" (or any other tree); for the original's "SaveFile" tree
-- the named save's kept picture (its header's); for its "LoadSave" tree a picture `Save:Screenshot` took, kept in the
-- game's kept things. An Overlay's `tree` and the combiner's rgbTree and alphaTree go this way. (An Overlay's picture
-- not found draws nothing here; the combiner's ends the original, `KrolBoot.pictureMissing`.)
local savePictures = {}
KrolBoot.savePictures = savePictures
function KrolBoot.treePicture(tree, name)
    if type(tree) ~= "string" or tree == "" or type(name) ~= "string" then return name end
    local up = string.upper(tree)
    local saveFile, loadSave = krol.program_text("trees", "save_file"), krol.program_text("trees", "load_save")
    if saveFile ~= "" and up == string.upper(saveFile) then
        if savePictures[name] == nil then
            local raw = krol.save_read("loadsave-" .. name) or ""
            local w, h, bytes = string.match(raw, "^(%d+),(%d+),(.*)$")
            savePictures[name] = false
            if w then
                local shown = "krol-savefile-" .. name
                krol.capture_put(shown, tonumber(w), tonumber(h), bytes)
                savePictures[name] = shown
            end
        end
        return savePictures[name] or ""
    end
    return name  -- (the LoadSave tree's pictures are the captures themselves, by name)
end
-- `KrolBoot.pictureMissing(name, tree)`: a picture that cannot be had from its tree. The original's loader hands its
-- line (the picture and the tree's name, the original's default tree when the tree given is "") straight to its message
-- box, shown only with the hidden DebugOutput setting, and the original then dies on the picture it released:
-- the line logged and the original left at once, with no message shown.
function KrolBoot.pictureMissing(name, tree)
    if type(tree) ~= "string" or tree == "" then tree = word("trees", "default_tree", "") end
    krol.log(string.format(word("trees", "extract_error", "picture %s was not found in tree %s"), tostring(name), tree))
    krol.end_program("", "")
end
do
    local rawOverlay = inner.draw.Overlay
    inner.draw.Overlay = function(r, u)
        local tree = r.tree
        if type(tree) ~= "string" or tree == "" or KrolBoot.overlayFilm(r.ovl) then return rawOverlay(r, u) end
        local was = r.ovl
        r.ovl = KrolBoot.treePicture(tree, was)
        local ok, why = pcall(rawOverlay, r, u)
        r.ovl = was
        if not ok then error(why, 0) end
    end
end

