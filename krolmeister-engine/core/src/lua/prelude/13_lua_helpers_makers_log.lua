-- Part of the Krolmeister Project (2019-2026).
-- ── Lua helpers and the makers' log ───────────────────────────────────────
-- Two helpers the later games add to Lua's own: whether two texts are the same, with and without regard
-- to capitals; or, as the original does when a third argument is true, their order, as a number below, at or
-- above zero (game 24's phone sorts its contacts so). (Only the number's sign is the original's: the
-- scripts compare it with zero.)
do
    local function order(a, b, ordered, lower)
        a, b = tostring(a), tostring(b)
        if lower then a, b = string.lower(a), string.lower(b) end
        if not ordered then return a == b end
        if a == b then return 0 end
        return a < b and -1 or 1
    end
    function string.comparenocase(a, b, ordered)
        -- (Games 22 to 25 and 01R: a third argument must be a yes or no; ordered, the answer is the difference of the
        -- first unequal letters, lowered, or of the lengths' ends.)
        if krol.feature.compareNoCaseByLetters then
            if ordered ~= nil and type(ordered) ~= "boolean" then error("bad argument #3 to 'comparenocase' (boolean expected)", 2) end
            if ordered then
                local x, y = string.lower(tostring(a)), string.lower(tostring(b))
                for i = 1, math.max(#x, #y) do
                    local p, q = string.byte(x, i) or 0, string.byte(y, i) or 0
                    if p ~= q then return p - q end
                end
                return 0
            end
        end
        return order(a, b, ordered, true)
    end
    function string.compare(a, b, ordered) return order(a, b, ordered, false) end
end
-- The later games' scripts write to a log of the makers' own, which nothing here keeps. (`Watch` gives it a value
-- to show while the makers' log is on screen: game 01R's phone does so.)
Log = { Write = function() end, ShowWarning = function() end, AddManager = function() end,
        Assert = function() end, Watch = function() end }
-- (Games 20 to 22 and the first and second Dossier games also bind WriteAll and Clear; the second Dossier game, WriteNaked, which takes one string,
-- strictly (a number is the library's argument error), and writes it to the makers' console and the debug file, both
-- off as shipped: none of the three shows a player anything.)
if krol.feature.logWriteAllClear then
    Log.WriteAll, Log.Clear = function() end, function() end
end
if krol.feature.logWriteNaked then
    function Log.WriteNaked(_, ...)
        local text = ...
        if type(text) ~= "string" then
            error(string.format("bad argument #1 to 'WriteNaked' (string expected, got %s)", select("#", ...) == 0 and "no value" or type(text)), 2)
        end
    end
end

Message = {}
function Message:EncodeRect(r) return r end
function Message:DecodeRect(r) return r end

