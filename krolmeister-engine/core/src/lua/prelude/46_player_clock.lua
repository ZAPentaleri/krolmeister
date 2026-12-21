-- Part of the Krolmeister Project (2019-2026).
-- ── the player's clock ────────────────────────────────────────────────────
-- The player's clock, as the later games' scripts read and write it: a table of days, hours and minutes. It is the
-- game's own clock (`flow`, saved with the game), seen so; a whole table put in its place sets the clock. (In
-- those games the scripts move the clock on themselves, through their timer controls; the engine does not.)
do
    local clock = setmetatable({}, {
        __index = function(_, k)
            if k == "days" then return flow.day end
            if k == "hours" then return math.floor(flow.minutes / 60) end
            if k == "minutes" then return math.floor(flow.minutes % 60) end
        end,
        __newindex = function(_, k, v)
            v = tonumber(v) or 0
            if k == "days" then flow.day = v
            elseif k == "hours" then flow.minutes = v * 60 + flow.minutes % 60
            elseif k == "minutes" then flow.minutes = math.floor(flow.minutes / 60) * 60 + v end
        end,
    })
    setmetatable(Player, {
        __index = function(_, k)
            if k ~= "time" then return nil end
            -- (Games 22 to 25 and 01R, as the original gives it: a new table of whole numbers at each reading; writing
            -- to it moves nothing.)
            if krol.feature.timeReadAsNewTable then
                return { days = math.floor(flow.day), hours = math.floor(flow.minutes / 60), minutes = math.floor(flow.minutes % 60) }
            end
            return clock
        end,
        -- (Player.name, the person being played, begins as "Nancy"; Player:Switch changes it: the tutorial
        -- switches to a tutor and back. Games 22 to 25 and 01R: each player's items go with them; see `swapItems`.)
        __newindex = function(t, k, v)
            if k == "time" and krol.feature.timeWriteNeedsAllFields then
                -- (Games 22 to 25 and 01R: days, hours and minutes are all needed, or it is an error; the play time's
                -- progress toward the next minute stays.)
                if type(v) ~= "table" then error("Player.time must be a table", 2) end
                for _, f in ipairs({ "days", "hours", "minutes" }) do
                    if v[f] == nil then error("Player.time must have a field '" .. f .. "'", 2) end
                end
                flow.day = tonumber(v.days) or 0
                flow.minutes = (tonumber(v.hours) or 0) * 60 + (tonumber(v.minutes) or 0)
            elseif k == "time" and type(v) == "table" then
                flow.day = tonumber(v.days) or flow.day
                flow.minutes = (tonumber(v.hours) or 0) * 60 + (tonumber(v.minutes) or 0)
            else
                rawset(t, k, v)
            end
        end,
    })
end

