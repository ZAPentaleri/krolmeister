-- Part of the Krolmeister Project (2019-2026).
-- ── paths ─────────────────────────────────────────────────────────────────
-- A path: points with the time at which each is reached; where it is at a time is asked of it.
local PathMeta = {}
local PathMethods = {}
PathMeta.__index = function(u, k)
    local path = krol.backing(u)
    local points = path.points
    if path.waypoints then
        if k == "time" then return path.waypoints[#path.waypoints] and path.waypoints[#path.waypoints].time or 0 end
        if k == "count" then return #path.waypoints end
    end
    if k == "time" then return points[#points] and points[#points].time or 0 end
    if k == "count" then return #points end
    return PathMethods[k]
end
function PathMethods:AddPoint(point)
    local points = krol.backing(self).points
    points[#points + 1] = { x = point.x or point[1] or 0, y = point.y or point[2] or 0, time = point.time or point[3] or 0 }
    -- (The first Dossier game: a point's third number is kept and curved as the other two.)
    if krol.feature.pathKeepsDepth then points[#points].z = tonumber(point.z) end
    krol.backing(self).helpers = nil
end
-- Where the path is at a time. As the original does: asked for straight lines, it goes evenly from each
-- point to the next; otherwise it follows a curve through the points, each stretch a cubic drawn by two helping
-- points worked out from the neighbors (the point plus half the way from the one before to the one after; and
-- the next point less half the way from this one to the one after next), the neighbors being counted round and
-- round among all the points but the last. Past its end it starts again if it is to go round (which it is
-- unless told otherwise), or stays at its last point.
local function pathHelpers(points)
    local n = #points
    local m = n - 1
    local helpers = {}
    for s = 0, m - 1 do
        local before, here, after, beyond = points[(s - 1) % m + 1], points[s + 1], points[(s + 1) % m + 1], points[(s + 2) % m + 1]
        helpers[s + 1] = { x1 = here.x + (after.x - before.x) / 2, y1 = here.y + (after.y - before.y) / 2,
                           x2 = after.x - (beyond.x - here.x) / 2, y2 = after.y - (beyond.y - here.y) / 2 }
        if here.z and after.z and before.z and beyond.z then
            helpers[s + 1].z1, helpers[s + 1].z2 = here.z + (after.z - before.z) / 2, after.z - (beyond.z - here.z) / 2
        end
    end
    return helpers
end
-- (The first Dossier game: a path whose points have a third number answers with three, the third curved as the
-- others; past the end on a looping path (at the end itself too) the time starts again; before the start on a looping
-- path the time is moved further back by as many rounds as it lies before it (as the original reckons it), and the
-- place found on the first stretch carried back beyond its first point; with no time at all the last point.)
function KrolBoot.pathPositionWithDepth(path, t, linear, loop)
    local points = path.points
    local n = #points
    local total = points[n].time
    local function at(p) return Vector:New(p.x, p.y, p.z) end
    if total <= 0 then return at(points[n]) end
    local back = false
    if t >= total then
        if not loop then return at(points[n]) end
        t = t - math.floor(t / total) * total
    elseif t < 0 then
        if not loop then return at(points[1]) end
        t = t + math.floor(t / total) * total
        back = true
    end
    if n == 1 then return at(points[1]) end
    local i = 2
    while not back and i < n and t > points[i].time do i = i + 1 end
    local a, b = points[i - 1], points[i]
    local f = b.time > a.time and (t - a.time) / (b.time - a.time) or 1
    if not back then f = math.max(0, math.min(1, f)) end
    local z = a.z and b.z
    if linear then return Vector:New(a.x + (b.x - a.x) * f, a.y + (b.y - a.y) * f, z and (a.z + (b.z - a.z) * f) or nil) end
    if path.helpers == nil or path.helpersFor ~= n then path.helpers, path.helpersFor = pathHelpers(points), n end
    local h = path.helpers[i - 1]
    local function between(p, q) return p + (q - p) * f end
    local function curve(p, h1, h2, q)
        local c1, c2, c3 = between(p, h1), between(h1, h2), between(h2, q)
        return between(between(c1, c2), between(c2, c3))
    end
    local cz = (z and h.z1) and curve(a.z, h.z1, h.z2, b.z) or nil
    return Vector:New(curve(a.x, h.x1, h.x2, b.x), curve(a.y, h.y1, h.y2, b.y), cz)
end
function PathMethods:GetPosition(t, linear, loop)
    local path = krol.backing(self)
    local points = path.points
    local n = #points
    if n == 0 then return Vector:New(0, 0) end
    t = tonumber(t) or 0
    if loop == nil then loop = true end
    if krol.feature.pathPositionWithDepth then return KrolBoot.pathPositionWithDepth(path, t, linear, loop) end
    local total = points[n].time
    if t > total then
        if not (loop and total > 0) then return Vector:New(points[n].x, points[n].y) end
        t = t - math.floor(t / total) * total
    elseif t < 0 then
        if not (loop and total > 0) then return Vector:New(points[1].x, points[1].y) end
        t = t - math.floor(t / total) * total
    end
    if n == 1 then return Vector:New(points[1].x, points[1].y) end
    local i = 2
    while i < n and t > points[i].time do i = i + 1 end
    local a, b = points[i - 1], points[i]
    local f = b.time > a.time and (t - a.time) / (b.time - a.time) or 1
    f = math.max(0, math.min(1, f))
    if linear then return Vector:New(a.x + (b.x - a.x) * f, a.y + (b.y - a.y) * f) end
    if path.helpers == nil or path.helpersFor ~= n then path.helpers, path.helpersFor = pathHelpers(points), n end
    local h = path.helpers[i - 1]
    local function between(p, q) return p + (q - p) * f end
    local x1, x2, x3 = between(a.x, h.x1), between(h.x1, h.x2), between(h.x2, b.x)
    local y1, y2, y3 = between(a.y, h.y1), between(h.y1, h.y2), between(h.y2, b.y)
    return Vector:New(between(between(x1, x2), between(x2, x3)), between(between(y1, y2), between(y2, y3)))
end
-- (As the original does from game 25 on: a path of waypoints, each a time and any number of
-- named values (`AddWaypoint{time = ..., x = ..., y = ...}`); `GetInterpolants(time, loop)` gives a table of each value
-- at that time, in a straight line from the waypoint before to the one after, the time going round the path's
-- length if it is to loop, else held at either end. `time` is the last waypoint's, `count` their number. The
-- driving map moves its cars so.)
function PathMethods:AddWaypoint(w)
    if type(w) ~= "table" then error("AddWaypoint needs a table", 2) end
    local t = tonumber(w.time)
    if not t then error("AddWaypoint needs a time", 2) end
    local path = krol.backing(self)
    path.waypoints = path.waypoints or {}
    local values = {}
    for k, v in pairs(w) do
        if k ~= "time" and type(v) == "number" then values[k] = v end
    end
    local i = #path.waypoints + 1
    while i > 1 and path.waypoints[i - 1].time > t do i = i - 1 end
    table.insert(path.waypoints, i, { time = t, values = values })
end
function PathMethods:GetInterpolants(t, loop)
    local ws = krol.backing(self).waypoints or {}
    local out = {}
    if #ws == 0 then return out end
    t = tonumber(t) or 0
    local first, last = ws[1].time, ws[#ws].time
    if loop and last > 0 and (t > last or t < 0) then t = t - math.floor(t / last) * last end
    local a, b = ws[1], ws[1]
    if t >= last then
        a, b = ws[#ws], ws[#ws]
    elseif t > first then
        local i = 2
        while i < #ws and ws[i].time < t do i = i + 1 end
        a, b = ws[i - 1], ws[i]
    end
    local f = b.time > a.time and (t - a.time) / (b.time - a.time) or 0
    for k, v in pairs(a.values) do
        local w = b.values[k]
        out[k] = w and (v + (w - v) * f) or v
    end
    for k, v in pairs(b.values) do
        if out[k] == nil then out[k] = v end
    end
    return out
end
-- (Games 20 to 23, 01R and the two Dossier games: `RemovePoint(n)` takes out the nth point, from 1, a number past the
-- points doing nothing. The second Dossier game's hint sparkle empties its path so before laying a new one.)
if krol.feature.pathRemovePoint then
    function PathMethods:RemovePoint(n)
        local path = krol.backing(self)
        local i = math.floor(tonumber(n) or 0)
        if i >= 1 and i <= #path.points then
            table.remove(path.points, i)
            path.helpers = nil
        end
    end
end
Path = {}
function Path:New(point)
    local u = krol.object({ points = {} }, PathMeta)
    -- (Games 20 to 25, 01R and the second Dossier game's paths are made empty, `Path:New({})`, and given waypoints after.)
    if krol.feature.pathMadeEmpty and type(point) == "table" and point[1] == nil and point.x == nil and point.time == nil then return u end
    -- (One point, or a list of them: the action panels give a thing's whole way across the screen at once.)
    if type(point) == "table" and type(point[1]) == "table" then
        for i = 1, #point do u:AddPoint(point[i]) end
    elseif point then
        u:AddPoint(point)
    end
    return u
end

