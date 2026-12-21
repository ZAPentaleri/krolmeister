-- Part of the Krolmeister Project (2019-2026).
-- ── talking sheets ────────────────────────────────────────────────────────
-- A talking sheet (the later games' Xsheet block): an animation sheet names up to four videos, where each is drawn in
-- the scene, and for every frame of the sheet which frame of each video shows; the videos are drawn together, the first
-- under the others (a body, then the head that says the line). The sheet's layout: a name of 30 bytes, the version, the
-- count of frames, the count of videos, four names of 33 bytes, two bytes, four rectangles of four 32-bit numbers, the
-- frames a second, then a row of four 32-bit frame numbers and eight bytes for every frame. As the scripts use it: the
-- sheet's name may be changed at any time and the block restarted; "frame" is read and written (a skipped line jumps to
-- "lastFrame"); a sheet that reaches its last frame stops there, says it is paused, and calls OnPause (it is not done:
-- the conversation waits on that call alone). Which video lies over which, and that a sheet holds its last frame, are
-- inferences. (Each game reads one layout whatever the version word says (every sheet of games 19 to 32 has 2
-- there): games 29 to 32 names of 64 bytes, so the rectangles at 296, the frames a second at 360 and the rows from 364;
-- game 19 and the first Dossier game no two bytes before the rectangles, so the rectangles at 170, the frames a second
-- at 234 and the rows from 238; every other game the layout above.)
local function readSheet(bytes)
    local nameSize = krol.feature.xsheetLongNames and 64 or 33
    local rects = 38 + 4 * nameSize + (krol.feature.xsheetNoGap and 0 or 2)
    if type(bytes) ~= "string" or #bytes < rects + 68 or bytes:sub(1, 6) ~= "XSHEET" then return nil end
    local function u16(at) local a, b = bytes:byte(at + 1, at + 2) return a + b * 256 end
    local function s32(at)
        local a, b, c, d = bytes:byte(at + 1, at + 4)
        local v = a + b * 256 + c * 65536 + d * 16777216
        if v >= 2147483648 then v = v - 4294967296 end
        return v
    end
    local sheet = { frames = u16(34), videos = {}, rows = {} }
    for i = 0, 3 do
        local name = bytes:sub(38 + i * nameSize + 1, 38 + i * nameSize + nameSize):match("^[^%z]*")
        local r = rects + i * 16
        sheet.videos[i + 1] = { name = name, at = Rect:New(s32(r), s32(r + 4), s32(r + 8), s32(r + 12)) }
    end
    sheet.fps = s32(rects + 64)
    if sheet.fps <= 0 then sheet.fps = 15 end
    for f = 0, sheet.frames - 1 do
        local at = rects + 68 + f * 24
        if at + 16 > #bytes then break end
        sheet.rows[f] = { s32(at), s32(at + 4), s32(at + 8), s32(at + 12) }
    end
    return sheet
end

local function closeSheet(r)
    for _, id in pairs(r.sheetIds or {}) do krol.movies_close(id) end
    r.sheetIds = nil
end

function KrolBoot.loadSheet(r)
    r.kindBegun = true
    closeSheet(r)
    r.sheetName = r.xsheet
    r.sheet = nil
    r.at = 0
    if type(r.xsheet) ~= "string" or r.xsheet == "" then return end
    r.sheet = readSheet(krol.data(r.xsheet))
    if not r.sheet then
        krol.log("no animation sheet named " .. tostring(r.xsheet))
        return
    end
    r.sheetIds = {}
    r.sheetFrameMs = {}
    for i, v in ipairs(r.sheet.videos) do
        if v.name ~= "" then
            local id, _, frameMs = krol.movie_open(v.name)
            if id then r.sheetIds[i], r.sheetFrameMs[i] = id, frameMs else krol.log("no movie named " .. v.name) end
        end
    end
    r.lastFrame = math.max(0, r.sheet.frames - 1)
    r.frame = 0
    r.shownFrame = 0
end
-- (Games 22 to 25 and 01R: a sheet's own start, on its first active frame before the record's script
-- `RunOnce`, loads the sheet named; see `workStream`.)
function KrolBoot.kindStart.Xsheet(u, r) KrolBoot.loadSheet(r) end

function work.Xsheet(u, r, dt)
    if not KrolBoot.works(r) then return end
    if not r.kindBegun or r.sheetName ~= r.xsheet then KrolBoot.loadSheet(r) end
    local sheet = r.sheet
    if not sheet then return end
    local step = 1000 / sheet.fps
    -- (A frame written by a script is gone to.)
    -- (Games 22 to 25 and 01R: a frame written is held within the sheet, and one written at the last frame marks the
    -- end.)
    local writtenEnd = false
    if r.frame ~= r.shownFrame and tonumber(r.frame) then
        local f = tonumber(r.frame)
        if krol.feature.sheetFrameHeldToEnd then
            f = math.max(0, math.min(r.lastFrame, math.floor(f)))
            writtenEnd = f >= r.lastFrame
        end
        r.at = f * step
    end
    if not r.paused then r.at = r.at + KrolBoot.clockStep(r.at, dt) end  -- (games 26 and 27: the first step 0.016 s)
    local frame = math.floor(r.at / step)
    -- (Games 22 to 25 and 01R: the end is marked only once the frame worked out is past the last, so the last
    -- frame shows its whole time first.)
    local atEnd = frame >= r.lastFrame
    if krol.feature.sheetFrameHeldToEnd then atEnd = writtenEnd or frame > r.lastFrame end
    if atEnd then
        frame = r.lastFrame
        -- (Reaching it, or being let go on while standing on it, it pauses there and says so again: the
        -- conversations let the sheet go on as a line starts whatever sheet is loaded, and a fidget that has
        -- been let go on at its end then waits on that call.)
        if not r.paused then
            r.frame, r.shownFrame = frame, frame
            if KrolBoot.forFramework ~= nil then
                KrolBoot.holdSelf(u, r)
                return
            end
            KrolBoot.pauseSelf(r)
            if type(r.OnPause) == "function" then
                local ok, why = pcall(r.OnPause, u)
                if not ok then krol.log("a sheet's OnPause stopped: " .. tostring(why)) end
            end
            return
        end
    end
    r.frame, r.shownFrame = frame, frame
end

