-- Part of the Krolmeister Project (2019-2026).
-- The Northbound Mail: the cabin telephone, Edmund's calls and his help on request, the ship's telegraph to the Lunds
-- once they have gone ashore for good, and the scripted moments that begin as Margo walks into a scene.

local function say(t) neo.say("player", t) end
local function act() return neo.var.act or 1 end
local function phase() return neo.var.phase or "morning" end

-- ── Edmund on request: the current task's first hint in his words, then a story ──
NB.STORIES = {
    "Did I tell you about the walrus at Kalvoy? It took my hat. My good hat. I've never been the same, and neither has the hat.",
    "In '92 we hit a storm off Lysnes, and Sverre sang to the passengers in the saloon. Badly. Nobody was sick after that. Out of politeness.",
    "The Silvik herring festival! Forty kinds of herring, and a brass band that only knew one tune.",
    "I once mislabeled a whole fjord. The entire printing. The fjord has never forgiven me.",
}
local function edmund_lines(phone)
    local n = (neo.var.story or 0) % #NB.STORIES + 1
    neo.var.story = n
    local tip = NB.edmund_tip()
    local t = {}
    if phone then t[#t + 1] = "Ashby here. Oh, it's you! They've got a phone in the lounge, isn't that marvelous." end
    if tip then t[#t + 1] = tip end
    t[#t + 1] = NB.STORIES[n]
    return t
end

NB.conversation("edmund_chat", {
    with = "edmund", start = "hi",
    nodes = { hi = { say = function()
        if neo.flag.f_painting_decoded and not neo.flag.f_edmund_notebook then
            NB.notebook()
            return NB.NOTEBOOK_LINES
        end
        return edmund_lines(false)
    end } },
})
NB.conversation("phone_chat", {
    with = "edmund_phone", start = "hi",
    nodes = { hi = { say = function()
        if neo.flag.f_painting_decoded and not neo.flag.f_edmund_notebook then
            NB.notebook()
            return NB.NOTEBOOK_LINES
        end
        return edmund_lines(true)
    end } },
})

function NB.phone()
    if neo.var.ring then
        local call = neo.var.ring
        return neo.talk(call)
    end
    if phase() == "night" or phase() == "night1" or phase() == "night4" then
        return say("It's late. Grandpa will be asleep, with his notebooks on his chest.")
    end
    if act() == 4 and phase() == "port" then return say("No answer. He's ashore at Lysnes already.") end
    neo.sound("sounds/ring.wav")
    neo.talk("phone_chat")
end

-- ── the telegraph to the Lunds (after they leave at Kalvoy) ─────────────────
NB.conversation("telegraph", {
    start = "form",
    nodes = { form = {
        say = function()
            if not neo.flag.f_lunds_gone then
                return { { "narrator", "A pad of forms: \"Addressee, message, sender.\"" },
                    "Everyone I'd want to ask is aboard. I can just walk over." }
            end
            return { { "narrator", "A telegram form. The Lunds' cottage on Kalvoy has no phone, but the post office there takes telegrams." } }
        end,
        replies = {
            { "WAS CAPTAINS CHAIR EMPTY AT TWO BELLS STOP MARGO", once = true, quiet = true,
              when = function() return neo.flag.f_lunds_gone and not neo.flag.ph_lunds_table end,
              say = { "Into the tray. The reply will come in the morning." },
              run = function() neo.var.telegram_chair = act() end },
            { "DID YOU SEE ANYTHING FROM STERN STOP MARGO", once = true, quiet = true,
              when = function() return neo.flag.f_lunds_gone and not neo.flag.ph_lunds_stern end,
              say = { "Into the tray. The reply will come in the morning." },
              run = function() neo.var.telegram_stern = act() end },
            { "Never mind.", quiet = true, done = true },
        },
    } },
})
function NB.telegraph() neo.talk("telegraph") end

-- Replies come the next morning.
function NB.tray()
    local got = false
    if neo.var.telegram_chair and neo.var.telegram_chair < act() then
        neo.var.telegram_chair = 99
        neo.say("narrator", "Telegram: YES EMPTY AT NINE STOP NO SIGNAL FOR PHOTOS SORRY STOP DAGNY")
        NB.know("k_chair_empty", "Telegram from Dagny: the captain's chair was empty at nine (two bells).")
        got = true
    end
    if neo.var.telegram_stern and neo.var.telegram_stern < act() then
        neo.var.telegram_stern = 99
        neo.say("narrator", "Telegram: ONE LIT PORTHOLE LOW DOWN AT TEN PAST NINE STOP SOMEONE MOVING STOP FELIX")
        neo.flag.k_porthole_heard = true
        NB.know("k_porthole_mailroom", "Telegram from Felix: one lit porthole low on the hull at 21:10, someone moving. The mail room's.")
        got = true
    end
    if not got then say("Empty. Replies come in the morning.") end
end

-- ── what begins as Margo walks in ───────────────────────────────────────────
local function ring(call)
    neo.var.ring = call
    neo.sound("sounds/ring.wav", { loops = 2 })
    neo.say("narrator", "The cabin telephone rings.")
    neo.talk(call)
end

NB.on_enter[#NB.on_enter + 1] = function(id)
    local f, a, p = neo.flag, act(), phase()
    if id == "s_cabin" then
        if neo.var.ring then ring(neo.var.ring) return true end
        if a == 2 and p == "evening" and f.f_music_done and not f.f_call2 then
            f.f_call2 = true
            NB.jump(2, "21:45")
            ring("e2")
            return true
        end
        if a == 3 and p == "evening" and not f.f_call3 then
            f.f_call3 = true
            NB.jump(3, "21:00")
            ring("e3")
            return true
        end
        if a == 5 and p == "morning" and not f.f_d5_news then neo.talk("d5_maren_news") return true end
    elseif id == "s_radio" then
        if a == 3 and p == "night" and not neo.busy() and not f.f_n3_radio_seen and not f["solved.receiver"] then
            f.f_n3_radio_seen = true
            say("The receiver's still warm. Whatever Vestby comes here for every odd bell, it comes in over this set.")
        end
    elseif id == "s_saloon" then
        if a == 1 and p == "evening" and not f.f_dinner_done then neo.talk("d1_dinner") return true end
    elseif id == "s_lounge" then
        if a == 2 and p == "evening" and not f.f_music_done then neo.talk("d2_music") return true end
    elseif id == "s_mailroom" then
        if p == "night1" and not f.f_n1_discovery then neo.talk("n1_discovery") return true end
        if a == 4 and p == "evening" and not f.f_sorting_intro then neo.talk("d4_sorting") return true end
    elseif id == "s_bridgewing" then
        if a == 3 and f.f_d3_bridge and not f.f_flags_done then neo.talk("d3_eskil_flags") return true end
        if a == 5 and not f.f_d5_lidal_chart then neo.talk("d5_lidal_chart") return true end
    elseif id == "p5_museum" then
        if a == 5 and p == "port" and f.f_tin_open and not f.f_finale_begun then NB.finale() return true end
    elseif id == "p3_quay" then
        if a == 3 and not neo.clock.between("00:00", "13:30") and not f.f_lunds_gone then
            f.f_lunds_gone = true
            neo.tasks.done("lunds")
        end
    end
    return false
end
