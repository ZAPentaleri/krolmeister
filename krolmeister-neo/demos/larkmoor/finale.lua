-- Part of the Krolmeister Project (2019-2026). MIT license.
-- The sealed workshop: the lark lock on the Skylark's case, the two letters, Julian breaking through, the evidence,
-- Friday's launch and the case summary.

local F, V = neo.flag, neo.var
local function say(t) neo.say("player", t) end
local function M(t) return { "player", t } end
local function N(t) return { "narrator", t } end
local function J(t) return { "julian", t } end
local function G(t) return { "gus", t } end
local function B(t) return { "beatrice", t } end
local function O(t) return { "odile", t } end
local function T(t) return { "toby", t } end

-- ── the workshop ────────────────────────────────────────────────────────────
L.scene("workshop", {
    title = "The Sealed Workshop",
    picture = function()
        if L.is("epilogue") then return "pictures/workshop-day.png" end
        if L.is("ending") then return "pictures/workshop-ending.png" end
        return "pictures/workshop-night.png"
    end,
    description = "A long attic under the rafters, lit by moonlight through cracked shutters. Benches are crowded with tin parts and tools under a hundred years of dust. The Clerk stands at the end of a brass floor track, one hand on a latch. On the center bench, under a glass case, something with wings.",
    color = "night",
    back = "pantry",
    on_enter = function()
        if not F.workshop_seen then
            F.workshop_seen = true
            say("Josiah's workshop. Nobody's been here since 1924. Except the dust.")
        end
    end,
    places = {
        { id = "case", label = "Glass case", rect = { 500, 335, 280, 173 }, shape = "box",
          on_click = function()
              if not F.case_open then return L.lark_lock() end
              if L.is("epilogue") then return say("The Skylark. Invented by Ada Quill, 1924.") end
              say("The Skylark. Silk and spring steel, and two letters beside it.")
          end },
        { id = "ada_letter", label = "Ada's letter", rect = { 800, 425, 128, 43 }, shape = "note", draw = true,
          when = function() return F.case_open and not F.ending_done end,
          on_click = function() L.read("doc_ada_letter", L.letters_read) end },
        { id = "josiah_letter", label = "Josiah's letter", rect = { 800, 479, 128, 43 }, shape = "note", draw = true,
          when = function() return F.case_open and not F.ending_done end,
          on_click = function() L.read("doc_josiah_letter", L.letters_read) end },
        { id = "benches", label = "Benches", rect = { 60, 450, 380, 144 }, shape = "table",
          look = "Tin parts, springs, a tiny pair of silk wings that didn't make the cut. Dust over everything." },
        { id = "clerk", label = "The Clerk", rect = { 300, 288, 88, 180 }, shape = "person",
          look = "Good Clerk. You knew the latch." },
        { id = "stair_door", label = "Bricked stair door", rect = { 1080, 144, 160, 378 }, shape = "door",
          on_click = function()
              if L.is("night3") and not F.case_open then return say("The bricks are shaking. He's nearly through.") end
              say("The bricked-up stair door, from the inside. It's got a hole in it now.")
          end },
    },
})

-- ── P10: the lark lock ──────────────────────────────────────────────────────
local HEAD = { "up", "forward", "down", "back" }
local WINGS = { "folded", "half open", "open", "raised" }
local TAIL = { "low", "level", "high", "fanned" }

local function draw_lark(draw, head, wings, tail)
    local brass, dark = { 214, 172, 64 }, { 140, 109, 34 }
    -- (Tail first, then wings, then the head, over the body drawn in the picture.)
    local tx, ty = 582, 220
    if tail == 1 then draw.line(tx, ty, 536, 263, brass, 14)
    elseif tail == 2 then draw.line(tx, ty, 521, 220, brass, 14)
    elseif tail == 3 then draw.line(tx, ty, 536, 176, brass, 14)
    else
        for k = -2, 2 do
            local a = math.pi + k * 0.32
            draw.line(tx, ty, tx + math.cos(a) * 65, ty + math.sin(a) * 65, brass, 7)
        end
    end
    local wx, wy = 636, 194
    if wings == 1 then draw.line(wx, wy, 572, 209, dark, 16)
    elseif wings == 2 then draw.line(wx, wy, 582, 155, dark, 16)
    elseif wings == 3 then draw.line(wx, wy, 528, 187, dark, 16) draw.line(wx, wy, 734, 184, dark, 11)
    else draw.line(wx, wy, 600, 104, dark, 16) draw.line(wx, wy, 669, 101, dark, 13)
    end
    local hx, hy, bx, by
    if head == 1 then hx, hy, bx, by = 708, 148, 719, 119
    elseif head == 2 then hx, hy, bx, by = 730, 187, 766, 187
    elseif head == 3 then hx, hy, bx, by = 716, 238, 734, 263
    else hx, hy, bx, by = 672, 162, 640, 158
    end
    draw.line(690, 202, hx, hy, brass, 16)
    draw.circle(hx, hy, 20, brass)
    draw.line(hx, hy, bx, by, dark, 7)
end

function L.lark_lock()
    V.lark_head, V.lark_wings, V.lark_tail = V.lark_head or 1, V.lark_wings or 1, V.lark_tail or 1
    neo.puzzle.custom({
        id = "lark",
        title = "The lark lock",
        picture = "pictures/skylark-case.png",
        draw = function(p, draw)
            draw_lark(draw, V.lark_head, V.lark_wings, V.lark_tail)
            draw.text(neo.text("Head: {head}.   Wings: {wings}.   Tail: {tail}.",
                { head = neo.text(HEAD[V.lark_head]), wings = neo.text(WINGS[V.lark_wings]), tail = neo.text(TAIL[V.lark_tail]) }),
                40, 612, 900, 34, 22, "white", -1, true)
            local function check()
                neo.sound("sounds/click.wav")
                if V.lark_head == 2 and V.lark_wings == 4 and V.lark_tail == 4 then p.solve() end
            end
            draw.spot("wings", 525, 72, 162, 115, function() V.lark_wings = V.lark_wings % 4 + 1 check() end)
            draw.spot("tail", 474, 162, 104, 119, function() V.lark_tail = V.lark_tail % 4 + 1 check() end)
            draw.spot("head", 669, 108, 126, 162, function() V.lark_head = V.lark_head % 4 + 1 check() end)
        end,
        on_solve = function()
            neo.countdown.stop()
            neo.timer.stop("race_tick")
            neo.sound("sounds/glass.wav")
            neo.say("narrator", "[Click. The glass case lifts.]")
            L.mark("case_open")
        end,
    })
end

-- Once both letters are read, Julian breaks through.
function L.letters_read()
    if F.read_doc_ada_letter and F.read_doc_josiah_letter and not F.ending_started then
        F.ending_started = true
        V.part = "ending"
        neo.talk("ending")
    end
end

-- ── the confrontation ───────────────────────────────────────────────────────
neo.conversation("ending", {
    with = "julian", start = "breakin", sketch = true,
    nodes = {
        breakin = {
            run = function() neo.sound("sounds/crash.wav") end,
            say = { N("[The bricks give way. A flashlight beam cuts the dust.]"),
                J("You. Of course it's you. Toby said you were good."),
                J("Where is it? The Hollin masterpiece?"),
                M("Right here. The Skylark. Ada Quill built it when she was seventeen."),
                J("That? A toy? I spent six months on a toy?"),
                M("You built a whole escape room to make other people solve Josiah's trail."),
                J("Clever, wasn't it? Can't prove a thing.") },
            go = "evidence",
        },
        evidence = {
            replies = {
                { "I photographed boot prints in the passage on Tuesday night. Look at your boots.",
                  when = function() return F.n2_bootprints_photo end,
                  say = { N("[Julian looks down. His boots are gray with the same dust.]"), J("...Fine.") },
                  set = { caught_on_camera = true }, go = "arrive" },
                { "\"I go home at six every night.\" Your words, on camera. It's one-twenty.",
                  when = function() return F.d3_julian_interview end,
                  say = { J("...You recorded that. Of course you did.") },
                  set = { caught_on_camera = true }, go = "arrive" },
                { "Winding the clocks was your idea. You wanted the box to play.", once = true,
                  when = function() return F.k_clocks_julian end,
                  say = { J("Atmosphere.") }, set = { motive_clocks = true } },
                { "Toby copies every session to you. You listened for the trail.", once = true,
                  when = function() return F.k_recordings end,
                  say = { J("Research.") }, set = { motive_recordings = true } },
                { "\"Copied, J.C.\" You found the lawyer's letter months ago.", once = true,
                  when = function() return F.k_julian_copied end,
                  say = { J("Archives are for reading.") }, set = { motive_archive = true } },
                { "You're standing in a hole you made in a sealed wall.",
                  say = { J("...") }, go = "arrive" },
            },
        },
        arrive = {
            say = { G("There he is! Into the wall, I said!"),
                B("Julian. You broke a sealed door in my house."),
                J("For a toy. Fine. Keep it."),
                B("Your contract ends tonight. The Trust will be in touch about the door."),
                N("[Julian leaves, down the broken stair.]"),
                B("(seeing the Skylark) \"The workshop is hers.\" Hers. Not my grandmother. Ada's."),
                M("He couldn't say it, so he built a way for the house to say it.") },
            run = function() L.mark("ending_done") end,
        },
    },
    on_end = function()
        L.begin("epilogue")
        neo.talk("epilogue")
    end,
})

-- ── the epilogue: Friday, launch day ────────────────────────────────────────
neo.conversation("epilogue", {
    with = "toby", start = "launch", sketch = false,
    nodes = {
        launch = {
            say = function()
                local out = { N("[Friday morning. Launch day.]"),
                    T("Launch day! And we have a brand-new room to build. \"The Apprentice's Workshop.\""),
                    B("The Skylark goes in the hall. With her name on it. \"Invented by Ada Quill, 1924.\"") }
                if F.d3_odile_reveal then
                    out[#out + 1] = O("My grandmother would have pretended not to care. And cried in the car.")
                else
                    out[#out + 1] = O("Margo, dear, Ada Quill was my grandmother. I came to find out what happened to her.")
                    out[#out + 1] = O("Now I know she walked out with her head up. That's her, all right.")
                end
                for _, line in ipairs({ O("May I?"), B("It's hers. That makes it yours.") }) do
                    out[#out + 1] = line
                end
                return out
            end,
        },
    },
    -- (The flight itself is the cutscene skylark_flight, in the manifest: it marks the flight as the Skylark lifts
    -- off, and Grandpa's last call comes once it has landed, or once it is skipped.)
    on_end = function() neo.cutscene.play("skylark_flight") end,
})
neo.on("skylark_flew", function() L.mark("epilogue_flew") end)
neo.on("skylark_landed", function() L.call() end)

-- ── the case summary ────────────────────────────────────────────────────────
L.PHOTOS = { "ph_ada", "ph_card", "ph_cam", "ph_study_now", "ph_kitchen_now", "ph_lawn_now", "vid_musicbox",
    "ph_bootprints", "ph_notebook", "vid_julian" }
L.LEADS = { "k_clocks_julian", "k_recordings", "k_julian_copied", "d3_toby_bookcase", "d3_odile_reveal", "e4_fairweather" }

function L.finish()
    local photos, matched, leads = 0, 0, 0
    for _, id in ipairs(L.PHOTOS) do if neo.journal.has(id) then photos = photos + 1 end end
    for _, f in ipairs({ "photoA_done", "photoB_done", "photoC_done" }) do if F[f] then matched = matched + 1 end end
    for _, f in ipairs(L.LEADS) do if F[f] then leads = leads + 1 end end
    local bait = {}
    if F.motive_clocks then bait[#bait + 1] = neo.text("he had the clocks wound so the box would play") end
    if F.motive_recordings then bait[#bait + 1] = neo.text("he listened to every group's recordings") end
    if F.motive_archive then bait[#bait + 1] = neo.text("he had read the lawyer's letter months before") end
    local hints = V.a1_hints_used or 0
    local summary = neo.text(hints == 1 and
        "Room: {time} left, {hints} hint. Photos and videos: {photos} of {all_photos}. Old photos matched: {matched} of 3. Extra leads: {leads} of {all_leads}." or
        "Room: {time} left, {hints} hints. Photos and videos: {photos} of {all_photos}. Old photos matched: {matched} of 3. Extra leads: {leads} of {all_leads}.",
        { time = L.time_text(V.a1_time_left), hints = hints, photos = photos, all_photos = #L.PHOTOS, matched = matched, leads = leads,
          all_leads = #L.LEADS }) .. (F.caught_on_camera and (" " .. neo.text("Julian: caught on camera.")) or "")
    neo.journal.add("summary", neo.text("Case summary.") .. " " .. summary ..
        (#bait > 0 and (" " .. neo.text("How the bait worked: {list}.", { list = table.concat(bait, "; ") })) or ""))
    neo.win(neo.text("The Skylark flew, with Ada's name on it.") .. " " .. summary)
end
