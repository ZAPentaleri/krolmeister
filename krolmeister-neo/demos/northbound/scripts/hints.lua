-- Part of the Krolmeister Project (2019-2026).
-- The Northbound Mail: hints, given by Edmund over the phone, in three steps (a nudge, more, the answer) for whatever
-- Margo is doing now. Calling Edmund from the cabin gives the first step in his own words. A puzzle open gives its own.

local f = neo.flag
local function act() return neo.var.act or 1 end
local function phase() return neo.var.phase or "morning" end
local function at(a, p) return act() == a and phase() == p end

-- The goal now, by the day, its part and what is done.
NB.GOALS = {
    { "handover", function() return at(1, "morning") and not f.f_d1_handover end,
      { "Film the parcel on the gangway before you board.", "Click the parcel Maren is holding.", "Click the parcel, then Board." } },
    { "meet", function() return at(1, "morning") end,
      { "Find me in the lounge, and meet the old captain.", "Talk to Edmund and to Captain Lidal in the lounge, forward.",
        "Talk to both of them in the lounge; when you've met them, the ship comes in to Silvik." } },
    { "knotboard", function() return at(1, "port") and not f.ph_knotboard end,
      { "The Net Loft, Margo. The board with the knots. Silvik's only famous thing, besides the fish.",
        "Go ashore by the gangway at the forward end of the cabin deck, then into the Net Loft Museum.",
        "In the Net Loft, look at the knot board and photograph it. Then back to the gangway before 15:30." } },
    { "lysnes", function() return at(4, "port") and not f.ph_log1901 end,
      { "Kari's station is just up from the quay. And the churchyard.", "Photograph the station log in the telegraph station.",
        "Photograph the station log, then back to the gangway before 15:30." } },
    { "dinner", function() return at(1, "evening") end,
      { "Dinner's in the saloon. Wear something without camera straps.", "Up the stairs from the aft corridor to the saloon.",
        "Go to the saloon and listen at each bell." } },
    { "night1", function() return phase() == "night1" and not f.f_n1_discovery end,
      { "Get some sleep, research assistant.", "Your bunk is in your cabin.", "Click the bunk." } },
    { "brick", function() return phase() == "night1" and not f.ph_brick end,
      { "Someone's shouting below. You'd better see. Wear a cardigan.", "Ask Tove if you can photograph the parcel.",
        "In the mail room, ask Tove \"Can I photograph it?\", then look at the seal, knot and paper and photograph it." } },
    { "bed1", function() return phase() == "night1" end,
      { "Bed, Margo.", "Back to cabin 214.", "Go back to your cabin and use the bunk." } },
    { "interviews", function() return at(2, "morning") and not (f.f_d2_tove_done and f.f_d2_maren_done and f.card3 and f.card4 and f.card5) end,
      { "Ask everyone where they were. Breakfast's a good place: they're all in the saloon.",
        "Breakfast in the saloon (Edmund, Runa, the Lunds); Maren in the forward corridor; Tove in the purser's office: ask about keys, dinner and the mail deck.",
        "Edmund: who left the table. Runa and the Lunds just by talking. Maren: the eight-bell check. Tove: keys, when dinner started, and the mail deck." } },
    { "timeline", function() return at(2, "morning") end,
      { "Every statement's in bells. Your card on the wall turns them into hours. I'd use a pencil.",
        "Open the casebook (the brass corner) and choose \"By the bells\".",
        "Six bells 19:00, eight bells 20:00, one 20:30, two 21:00, three 21:30, four 22:00, and the last eight bells is midnight." } },
    { "postoffice", function() return at(2, "port") and not f.ph_postoffice end,
      { "Photograph the old post office, would you? The posthorn's carved.", "Up the lane from the gangway to the post office.",
        "In the post office, photograph the facade (and the old codes poster), then back to the gangway." } },
    { "music", function() return at(2, "evening") and not f.f_music_done end,
      { "Music night in the lounge. Sit near the front.", "The lounge, aft facing.", "Go to the lounge and listen." } },
    { "bed2", function() return at(2, "evening") end,
      { "It's late. Back to your cabin.", "Your cabin, 214.", "Go back to your cabin." } },
    { "night2", function() return at(2, "night") and not f.f_n2_done end,
      { "Footsteps? On a ship? Probably a ghost. Go and look. Carefully.",
        "The watchman walks a round at each bell: forward, aft, forward, then back to his stool below. Hide in the linen locker in the forward corridor.",
        "Wait in the linen locker until five bells' round has gone aft (22:34), then go down the stairs to the mail room door." } },
    { "sleep2", function() return at(2, "night") end,
      { "Back to bed before the watchman sees you.", "Hide in the linen locker while he walks; go aft when he's gone down.",
        "When the footsteps go down the stairs, go aft to your cabin and use the bunk." } },
    { "flags", function() return at(3, "morning") and not f.f_flags_done end,
      { "The boy with the flags. Help him and he'll help you. That's how boys work.", "Eskil's on the aft deck.",
        "Talk to Eskil on the aft deck and go to the bridge wing with him." } },
    { "eskil", function() return at(3, "morning") and not f.f_eskil_talked end,
      { "He trusts you now. Ask him things.", "Talk to Eskil on the bridge wing.", "Ask Eskil everything: two bells, the key, the knot, the antiques man." } },
    { "knot", function() return at(3, "morning") end,
      { "Didn't you photograph a board of knots for me? Compare it with your brick.",
        "Open the casebook and compare the brick photo with the knot board.",
        "Compare the brick and the knot board in the casebook, and choose the Packet Hitch (or ask Eskil about the knot)." } },
    { "painting", function() return at(3, "port") and not f.ph_painting end,
      { "The poster in the lounge is a copy. The real painting hangs at Kalvoy light.", "Up the path to the lighthouse cafe.",
        "In the lighthouse, look at the painting and photograph it." } },
    { "decode", function() return act() == 3 and (phase() == "port" or phase() == "evening") and not f.f_painting_decoded end,
      { "Compare the painting with the lounge poster. Something's missing from one of them.",
        "Open the casebook and compare the poster with the painting; then read the flags with Eskil's card.",
        "Click the headland on the painting; then HELP, COMING, LAND." } },
    { "board", function() return phase() == "port" and act() < 5 end,
      { "Mind the whistle. Back aboard before she sails.", "Go back to the gangway.",
        "At the gangway, choose \"Stay aboard till we sail\"." } },
    { "edmund3", function() return at(3, "evening") end,
      { "Tell me about Kalvoy. Then I'll ring you.", "Talk to Edmund in the lounge, then go to your cabin.", "Go to your cabin for Edmund's call." } },
    { "radio3", function() return at(3, "night") and not f.k_case_hint and not f.f_case_opened end,
      { "That Vestby and his radio room. If the shore's sending him something, I'd want to hear it too.",
        "Go to the radio room while he isn't in it (the watchman sits on his stool until five bells) and tune the receiver.",
        "On the receiver: Tuning 4 for Kalvoy Radio, Clarifier 150, then write it down." } },
    { "night3", function() return at(3, "night") and not f.f_case_opened end,
      { "That Vestby. Odd bells, the boy said? Then your even bells are free.",
        "He's in the radio room from each odd bell (22:30, 23:30...) for twenty minutes. Wait in your cabin until the watchman's round is over, then go to 235.",
        "Open the case with 1901, the rescue year. Leave before he's back (twenty past)." } },
    { "sleep3", function() return at(3, "night") end,
      { "Back to bed before anyone sees you.", "Your cabin, avoiding the watchman's round.", "Go to your cabin and use the bunk." } },
    { "notebook", function() return at(4, "morning") and not f.f_edmund_notebook end,
      { "I'm sure that painting meant something. Have you compared it with the poster? Then ring me.",
        "Compare the poster and the painting in the casebook, read the flags, then call Edmund from your cabin.",
        "Casebook: poster and painting, the headland, HELP COMING LAND. Then the cabin telephone." } },
    { "kari", function() return at(4, "morning") and not f.f_d4_lidal_kari end,
      { "Sverre's in the lounge. Ask him about his grandmother.", "Talk to Captain Lidal in the lounge.",
        "Ask Captain Lidal: \"Your grandmother was Kari Aune.\"" } },
    { "tove4", function() return at(4, "morning") end,
      { "Tove wants help with the mail. Go. Mail is where parcels live.", "Tove's in the purser's office.", "Talk to Tove." } },
    { "sorting", function() return at(4, "evening") and not f["solved.sorting"] end,
      { "Help Tove with the sorting. Mail is where parcels live.", "Click the parcels on the table, then their sacks.",
        "Codes to their sacks; KH-07 to the query shelf." } },
    { "confront", function() return at(4, "evening") and not f.f_lidal_confessed end,
      { "Ask him about the parcel. Gently.", "Show him what you know: the knot, Eskil, the key, Kari.",
        "Packet Hitch; Eskil saw him; the master key; Kari Aune was his grandmother." } },
    { "engraving", function() return at(4, "evening") end,
      { "Photograph whatever's under that plate.", "Photograph the engraving.", "Click \"Photograph it\"." } },
    { "bed4", function() return phase() == "night4" end,
      { "Sleep, Margo. Tomorrow's the opening.", "Your bunk.", "Use the bunk." } },
    { "chart", function() return act() == 5 and phase() == "morning" end,
      { "Sverre says bearings go backward from the mark. I never understood it. You will.",
        "On the bridge wing chart, draw the engraving's bearings from the spire and Seal Skerry, turned around by 180.",
        "Spire at 240, Seal Skerry at 130. They cross at Skarsund." } },
    { "cove", function() return act() == 5 and not f.f_tin_open end,
      { "Cairns hold tins, Sverre says. Tins hold paper. Paper holds the past.",
        "Take the coast path to the cove and use Lidal's knife on the cairn.",
        "Knife on the cairn; then the knife on the tin in your bag." } },
    { "museum", function() return act() == 5 end,
      { "Five o'clock, Margo. Five!", "Go to the museum before 17:00.", "From the quay, go to the museum." } },
}

local list = {}
for _, g in ipairs(NB.GOALS) do list[#list + 1] = { id = g[1], when = g[2], steps = g[3] } end
neo.hints(list)

function NB.goal()
    for _, g in ipairs(NB.GOALS) do
        if g[2]() then return g end
    end
end
function NB.edmund_tip()
    local g = NB.goal()
    return g and g[3][1] or nil
end
