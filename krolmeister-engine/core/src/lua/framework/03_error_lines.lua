-- Part of the Krolmeister Project (2019-2026).
-- ── the original's error lines ──────────────────────────────────────────────────────────────────────────────
-- `KrolBoot.errorLine(caption, line)`, the original's error writer (not its warning writer, which only logs): the
-- line logged as "caption: line", and the new game, load or exit asked for canceled; at the next frame's first step the
-- game is torn down and the original leaves with no message shown (as with the shipped settings, DebugOutput=0, whose
-- box shows only when that hidden setting is on). A line written during the start-up step
-- (`KrolBoot.starting`) tears nothing down: the game's frames no longer run, and Escape or F10 then leave (see
-- `KrolBoot.stopped` in framework/45_each_frame.lua). For the rest of that frame: each stream still reached has its clock
-- moved on, but its records' work and its change of scene are passed over (the stream working when the line is written
-- finishes its records); a scene that ends tells none of its records after that OnDie, the tear-down's included
-- (`KrolBoot.errorRaised`).
-- With the hidden DebugOutput setting on (`krol.debug_output`, a Krolmeister setting off unless a player turns it on;
-- in the original the INI's DebugOutput), as game 31 does it: the error writer and the warning writer
-- (`KrolBoot.warnLine`) each keep their line, its kind and the text "caption: text" (the log's text); at the end of
-- every frame's update the kept lines are joined, each "<separator><mark> <text>" by the original's line form, the
-- separator nothing for the first and a line break after, the mark the original's "Error:" or "Warning:", and shown in
-- the original's box (the text and a line break, its caption the original's), the list emptied.
-- A frame of warnings only goes on after its box; an error line's box shows at the end of its frame, and the next frame
-- tears the game down (lines written since shown after the tear-down), the window then idle: its last frame held, no
-- sound, only Escape or F10 going down or the window's close leaving (`KrolBoot.stopped`). The box is the platform's
-- (`krol.show_box`, every client's box over the game); a platform that shows none keeps the stub: the boxes holding an
-- error line are shown together as the game ends, and warnings are only logged. Each line's
-- caption: a record's script's the record's path (`KrolBoot.recordPath`), the others the original's place names.
KrolBoot.keptLines, KrolBoot.boxesOwed = {}, {}
-- (Whether an error line has been written and the game not yet torn down: the original's error flag.)
function KrolBoot.errorRaised()
    return KrolBoot.pending ~= nil and KrolBoot.pending.failed == true
end
local function keepLine(kind, caption, line)
    if not (krol.debug_output and krol.debug_output()) then return end
    local kept = KrolBoot.keptLines
    kept[#kept + 1] = { kind = kind, text = (caption ~= "" and caption .. ": " or "") .. tostring(line) }
end
function KrolBoot.errorLine(caption, line)
    caption = tostring(caption or "")
    krol.log((caption ~= "" and caption .. ": " or "") .. tostring(line))
    keepLine("error", caption, line)
    local p = KrolBoot.pending
    p.new, p.load, p.exit = nil, nil, nil
    if KrolBoot.starting then KrolBoot.stopped = true else p.failed = true end
end
-- `KrolBoot.warnLine(caption, line)`, the original's warning writer: logged, and kept for the box as above.
function KrolBoot.warnLine(caption, line)
    caption = tostring(caption or "")
    krol.log((caption ~= "" and caption .. ": " or "") .. tostring(line))
    keepLine("warning", caption, line)
end
-- (The kept lines joined in the original's form and emptied: the text, "" when none, and whether an error line is in
-- it.)
local function joinKept()
    local kept = KrolBoot.keptLines
    if #kept == 0 then return "", false end
    KrolBoot.keptLines = {}
    local form = word("error-box", "line", "")
    local out, hasError = {}, false
    for i, e in ipairs(kept) do
        if e.kind == "error" then hasError = true end
        local mark = e.kind == "error" and word("error-box", "error", "(error)") or word("error-box", "warning", "(warning)")
        out[i] = string.format(form, i == 1 and "" or "\r\n", mark, e.text)
    end
    return table.concat(out), hasError
end
-- The box at the end of a frame's update (and after a tear-down): the kept lines shown by the platform; with none to
-- show it, a box holding an error line is owed to the game's end (the stub). Answers whether one is owed.
function KrolBoot.boxAtFrameEnd()
    local text, hasError = joinKept()
    if text == "" then return false end
    if krol.show_box and krol.show_box(text .. "\n", word("error-box", "caption", "(the program's errors)")) then return false end
    if hasError then KrolBoot.boxesOwed[#KrolBoot.boxesOwed + 1] = text .. "\n" end
    return hasError
end
-- (The stub's box for `krol.end_program`: the boxes owed and any lines still kept, emptied; none, nothing shown.)
function KrolBoot.errorBox()
    local text = joinKept()
    local owed = KrolBoot.boxesOwed
    if text ~= "" then owed[#owed + 1] = text .. "\n" end
    KrolBoot.boxesOwed = {}
    if #owed == 0 then return "", "" end
    return table.concat(owed), word("error-box", "caption", "(the program's errors)")
end
-- (Whether the error box is the original's, shown by the platform as the game goes on, the window then idle.)
function KrolBoot.boxesShown()
    return krol.debug_output ~= nil and krol.debug_output() and krol.shows_boxes ~= nil and krol.shows_boxes()
end
local errorLine = KrolBoot.errorLine

