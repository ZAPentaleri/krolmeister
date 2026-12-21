-- Part of the Krolmeister Project (2019-2026).
-- The Northbound Mail: the night patrol (nights 2 and 3). The watchman, Mr. Strand, sits on his stool on the mail
-- deck from four bells; at each bell after that he walks a round: the forward corridor (+0 to +4 minutes), the aft
-- corridor (+4 to +8), the forward corridor again (+8 to +12), then back to his stool. Footsteps are heard as he moves,
-- and a creak a little before he walks in where Margo is. On night 3 Mr. Vestby goes to the radio room at every odd
-- bell for twenty minutes, walking back through the forward corridor; Margo, in the radio room, hears his door as
-- early as she would the creak. Caught: back to the cabin, fifteen minutes lost; caught three times in a night, the
-- game is lost (trying again starts the night over at 22:00).

local FORE, AFT, LOWER = "s_corridor_fore", "s_corridor_aft", "s_lower"

-- Where the watchman and Mr. Vestby are at a minute of the day: their schedules in the manifest (the watchman's
-- rounds at every bell; Vestby in the mail room on night 2, at the radio every odd bell on night 3).
neo.on("nb.vestby_mailroom", function() return neo.var.act == 2 end)
neo.on("nb.vestby_rounds", function() return neo.var.act ~= 2 end)
function NB.watchman_at(m) return (neo.where("strand", nil, m % 1440)) end
function NB.vestby_at(m) return (neo.where("vestby", nil, m % 1440)) end

-- Places where the watchman never looks.
local SAFE = { s_cabin = true, s_locker = true, s_mailroom = true, s_mailroom_watch = true, s_vestby_cabin = true, s_radio = true }

local function here() return (neo.scene_now()) end

local function heard(text) neo.say("narrator", text) end

-- Each minute of a patrolled night: what is heard, and whether Margo is caught.
function NB.night_minute(m)
    local me = here()
    local was, now = NB.watchman_at(m - 1), NB.watchman_at(m)
    if was ~= now and now ~= me then
        if now == FORE then
            heard(was == LOWER and "Footsteps on the stairs, coming up." or "Footsteps, forward.")
        elseif now == AFT then
            heard("Footsteps, aft.")
        else
            heard("Footsteps going down the stairs. The stool creaks.")
        end
    end
    local ahead = NB.setting(NB.CREAK_AHEAD)
    local soon = NB.watchman_at(m + ahead)
    if soon == me and now ~= me and not SAFE[me] then
        -- (neo.var.creak_at: the minute the first creak of his round was heard.)
        if NB.watchman_at(m - 1 + ahead) ~= me then neo.var.creak_at = m % 1440 end
        heard("A creak, close. Someone's coming this way.")
    end
    if neo.var.act == 2 then
        if m % 1440 == NB.min_of("22:34") then heard("A door clicks, forward. Soft footsteps, going down.") end
        if m % 1440 == NB.min_of("23:04") then
            if me == "s_mailroom_watch" then
                heard("The flashlight goes out. Vestby slips past the door's window and up the stairs. He never looks your way.")
            else
                heard("Soft footsteps, coming up from below. A door clicks, forward.")
            end
        end
    else
        local vwas, vnow = NB.vestby_at(m - 1), NB.vestby_at(m)
        if me == "s_radio" and vnow ~= "s_radio" and NB.vestby_at(m + ahead) == "s_radio"
            and NB.vestby_at(m - 1 + ahead) ~= "s_radio" then
            heard("A door clicks, forward. Someone's coming to the radio room.")
        end
        if vwas ~= vnow and vnow == "s_radio" and me ~= "s_vestby_cabin" then heard("A door, forward. Footsteps toward the radio room.") end
        if m % 60 == 47 and me == "s_vestby_cabin" then heard("Footsteps in the corridor. Coming this way. Vestby!") end
        if m % 60 == 47 and me == "s_radio" then heard("Footsteps outside. Someone's coming to the radio room.") end
    end
    NB.check_caught(m)
end

function NB.check_caught(m)
    if neo.var.phase ~= "night" or neo.var.lost then return end
    m = m or NB.minute()
    local me = here()
    if not SAFE[me] and NB.watchman_at(m) == me then return NB.caught("strand") end
    if neo.var.act == 3 then
        local v = NB.vestby_at(m)
        if v == me and (me == "s_vestby_cabin" or me == "s_radio" or me == FORE) then return NB.caught("vestby") end
    end
end

NB.CAUGHT_LINES = {
    strand = { "Miss Ashby. Bed, please.", "Again? I'll walk you back. Slowly.", "That's three. I'm fetching your grandfather." },
}
function NB.caught(by)
    local n = (neo.var.catches or 0) + 1
    neo.var.catches = n
    if by == "vestby" then
        if here() == "s_radio" then
            neo.say("vestby", "The radio room is for crew. And for me. Good night.")
        else
            neo.say("vestby", "Miss Ashby. My cabin. How bold. Out. Now.")
        end
    else
        neo.say("strand", NB.CAUGHT_LINES.strand[math.min(n, 3)])
    end
    if n >= 3 then
        return NB.lose(NB.TEXT.L2)
    end
    neo.clock.advance(15)
    neo.go("s_cabin")
end

-- Entering a scene at night: walking in on the watchman (or Vestby) is a catch.
NB.on_enter[#NB.on_enter + 1] = function(id)
    if neo.var.phase == "night" then NB.check_caught() end
    return false
end
