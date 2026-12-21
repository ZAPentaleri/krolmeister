-- Part of the Krolmeister Project (2019-2026).
-- The Northbound Mail: the five ports, one or two places each, and the close-ups found there. Ashore the clock runs
-- (24 game minutes to a real minute); walking between two places of a port takes ten minutes; the coast path to the
-- cove at Kvalhamn takes forty-five each way.

local function say(t) neo.say("player", t) end
local function walk(scene, minutes) return function() NB.walk(scene, minutes) end end

-- A port's gangway: back aboard once the errand for Edmund is done.
function NB.board()
    local port = NB.port()
    if port.errand and not neo.flag[port.errand] then return say(port.errand_text) end
    if neo.var.act == 2 and not neo.flag.f_vestby_aboard then return neo.talk("d2_vestby_gangway") end
    neo.talk("board")
end
NB.conversation("board", {
    start = "ask",
    nodes = {
        ask = {
            say = { { "narrator", "The Aurora's gangway." } },
            replies = {
                { "Stay aboard till we sail.", done = true, run = function() NB.sail() end },
                { "Go aboard for now.", quiet = true, done = true, run = function() neo.go("s_corridor_fore") end },
                { "Not yet.", quiet = true, done = true },
            },
        },
    },
})

local function gangway(rect)
    return { id = "gangway", label = "Gangway", rect = rect, shape = "exit", pointer = "go", on_click = function() NB.board() end }
end
local function photograph(id, label, rect, ph, after)
    return { id = id, label = label, rect = rect, shape = "picture",
        on_click = function()
            if NB.photo(ph) then
                if after then after() end
            else
                say("Already in the journal.")
            end
        end }
end

-- ── Silvik ──────────────────────────────────────────────────────────────────
NB.scene("p1_square", {
    title = "Silvik Harbor Square",
    color = "brick",
    description = "Red fish sheds on stilts, a bronze fisherman statue, and a newsstand with its shutter half down. " ..
        "Gulls own the square. Behind the sheds, a big tarred building: the Net Loft Museum.",
    places = {
        NB.person("newsstand", "Newsstand", { 80, 252, 220, 306 }, "p1_newsagent", nil, "sand"),
        { id = "netloft", label = "Net Loft Museum", rect = { 400, 216, 300, 324 }, shape = "door", pointer = "go",
          on_click = walk("p1_netloft") },
        { id = "statue", label = "Statue", rect = { 780, 234, 140, 306 }, shape = "person", color = "brass",
          look = "A bronze fisherman, hauling a bronze net. The gulls have opinions about him." },
        gangway({ 940, 540, 300, 79 }),
    },
})

NB.scene("p1_netloft", {
    title = "Silvik Net Loft Museum",
    color = "wood",
    description = "A dim, tar-smelling loft hung with old nets and glass floats. A model of a 1900s mail packet in a " ..
        "case. On the end wall, a varnished board shows twelve knots, each with a little brass label.",
    places = {
        { id = "knotboard", label = "Knot board", rect = { 440, 198, 400, 270 }, shape = "painting", zoom = "c_knotboard" },
        { id = "model", label = "Mail packet model", rect = { 80, 360, 280, 162 }, shape = "box",
          look = "\"Packet crews tied the mail sacks with their own knot.\" Huh." },
        { id = "door", label = "Door", rect = { 1000, 198, 160, 342 }, shape = "door", pointer = "go", on_click = walk("p1_square") },
    },
})

NB.scene("c_knotboard", {
    title = "The Net Loft's knot board",
    closeup = true,
    picture = "pictures/c_knotboard.png",
    places = {
        photograph("photo", "Photograph", { 500, 612, 280, 72 }, "ph_knotboard", function()
            neo.tasks.done("knotboard")
            say("Twelve knots, all labeled. Edmund will love it.")
            neo.flag.f_knotboard_photo = true
        end),
    },
})

-- ── Brannfjord ──────────────────────────────────────────────────────────────
NB.scene("p2_lane", {
    title = "Strandgata, Brannfjord",
    color = "sky",
    description = "A lane of painted wooden houses along the fjord. One window says \"K. VESTBY: ANTIQUES & FINE OLD " ..
        "THINGS\" in gold leaf; a card on the door reads \"Closed. Gone north on business.\" Down the lane, the gangway.",
    places = {
        photograph("window", "Shop window", { 80, 234, 320, 270 }, "ph_vestby_window", function()
            say("A framed letter: \"With thanks for discreet services. The Rask Coastal Line, 2019.\"")
            NB.know("k_vestby_rask")
        end),
        { id = "postoffice", label = "Post office", rect = { 480, 216, 260, 324 }, shape = "door", pointer = "go",
          on_click = walk("p2_postoffice") },
        gangway({ 880, 540, 340, 79 }),
    },
})

NB.scene("p2_postoffice", {
    title = "Brannfjord Old Post Office",
    color = "cream",
    description = "A white wooden post office of 1890, still working, with a carved posthorn over the door. Inside: " ..
        "brass grilles, a scale with weights, and a framed poster: \"Route Codes of the Coast, 1952-2009\".",
    places = {
        photograph("facade", "Facade", { 60, 216, 300, 306 }, "ph_postoffice", function()
            neo.tasks.done("postoffice")
            say("For Edmund. Carved posthorn and everything.")
        end),
        photograph("oldcodes", "Old codes poster", { 420, 198, 280, 216 }, "ph_oldcodes", function()
            say("KH-07: Kvalhamn, to be called for. Poste restante, the old way.")
            NB.know("k_oldcodes")
        end),
        NB.person("postmistress", "Postmistress", { 780, 252, 140, 306 }, "p2_postmistress", nil, "cream"),
        { id = "door", label = "Door", rect = { 1000, 198, 160, 342 }, shape = "door", pointer = "go", on_click = walk("p2_lane") },
    },
})

-- ── Kalvoy ──────────────────────────────────────────────────────────────────
-- (The Lunds wait on the quay by their schedule in the manifest, until 13:30 or until they have gone.)
local function lunds_here() return neo.here("lunds", "p3_quay") end
NB.scene("p3_quay", {
    title = "Kalvoy Quay",
    color = "sage",
    description = function()
        local t = "A low island of rock and grass under an enormous sky. A bus shelter, a stack of lobster pots, and a white lighthouse on the hill."
        if lunds_here() then t = t .. " The Lunds sit on their suitcases." end
        return t
    end,
    places = {
        NB.scheduled("lunds", NB.person("lunds", "The Lunds", { 120, 270, 220, 288 }, "d3_lunds_goodbye", nil, "plum")),
        { id = "pots", label = "Lobster pots", rect = { 400, 396, 220, 144 }, shape = "crate", look = "They smell exactly like lobster pots." },
        { id = "path", label = "Path to the lighthouse", rect = { 680, 216, 240, 306 }, shape = "exit", pointer = "go",
          on_click = walk("p3_lighthouse") },
        gangway({ 940, 540, 300, 79 }),
    },
})

NB.scene("p3_lighthouse", {
    title = "Kalvoy Lighthouse Cafe",
    picture = "pictures/lighthouse.png",
    description = "A round room at the lighthouse's foot, all windows and wind. Over the counter hangs the original rescue painting.",
    places = {
        { id = "painting", label = "Painting", rect = { 400, 90, 480, 270 }, shape = "painting", zoom = "c_painting" },
        { id = "card", label = "Card on the counter", rect = { 760, 387, 140, 54 }, shape = "note", draw = true,
          look = "\"The rescue of the Fulmar men. Commissioned by Capt. T. Rask, 1903. Given to the light, 1950.\"" },
        { id = "waffles", label = "Waffle iron", rect = { 300, 414, 180, 72 }, shape = "machine",
          look = "Waffles with sour cream and jam. Later. Detective first." },
        { id = "back", label = "Path back", rect = { 40, 180, 120, 396 }, shape = "door", draw = true, pointer = "go",
          on_click = walk("p3_quay") },
    },
})

NB.scene("c_painting", {
    title = "The rescue painting",
    closeup = true,
    picture = "pictures/c_painting.png",
    places = {
        photograph("photo", "Photograph", { 500, 612, 280, 72 }, "ph_painting", function()
            neo.tasks.done("painting")
            say("It's bigger than the poster. There's a whole headland on the left.")
        end),
    },
})

-- ── Lysnes ──────────────────────────────────────────────────────────────────
NB.scene("p4_station", {
    title = "Lysnes Telegraph Station",
    color = "red",
    description = "A tiny red station on a point, now a one-room museum. A brass Morse key on a table, a glass case " ..
        "holding the station log of 1901 open at August, and photographs of the telegraphists who served here.",
    places = {
        photograph("log", "Station log", { 60, 324, 280, 162 }, "ph_log1901", function()
            say("18 August 1901, sent from this station. \"Send ship. N. Aune.\"")
            NB.know("k_telegram1901", "Lysnes station log, 18 August 1901: \"Eleven Fulmar men alive at Sisters Cove under twin peaks. Send ship. N. Aune.\" 19 August: \"Coming. Rask.\"")
            neo.tasks.done("station")
            NB.doc("log1901")
        end),
        { id = "photos", label = "Telegraphists' photos", rect = { 380, 180, 300, 162 }, shape = "picture",
          on_click = function()
              say("\"Kari Aune, telegraphist here 1923-1962.\" She has his eyes. Lidal's.")
              NB.know("k_kari_station", "Lysnes: \"Kari Aune, telegraphist here 1923-1962.\"")
          end },
        { id = "key", label = "Morse key", rect = { 400, 396, 180, 90 }, shape = "machine",
          on_click = function()
              neo.sound("sounds/morse.wav")
              say("Dit-dah. It still clicks.")
          end },
        NB.scheduled("edmund", NB.person("edmund", "Edmund", { 660, 270, 140, 306 }, "d4_edmund_station", nil, "orange")),
        { id = "church", label = "Path to the church", rect = { 860, 216, 180, 288 }, shape = "exit", pointer = "go",
          on_click = walk("p4_church") },
        gangway({ 940, 540, 300, 79 }),
    },
})

NB.scene("p4_church", {
    title = "Lysnes Churchyard",
    color = "moss",
    description = "A small white church in a ring of birches, and leaning stones in the grass. Wind combs the grass " ..
        "flat. Near the wall, a plain gray stone.",
    places = {
        photograph("stone", "Gray stone", { 500, 306, 220, 234 }, "ph_grave", function()
            say("\"Nils Aune, 1872-1938. Han bar dem heim.\" He brought them home.")
            NB.know("k_aune_grave")
        end),
        { id = "back", label = "Path back", rect = { 80, 540, 300, 79 }, shape = "exit", pointer = "go", on_click = walk("p4_station") },
    },
})

-- ── Kvalhamn ────────────────────────────────────────────────────────────────
NB.scene("p5_quay", {
    title = "Kvalhamn Quay",
    color = "slate",
    description = "A busy northern harbor of cranes and fish halls; above them a town of colored houses climbing to a " ..
        "white church with a green spire. A signpost: \"Polar Museum 600 m\" and \"Coast path: Skarsund 3 km\".",
    places = {
        { id = "museum", label = "Museum", rect = { 80, 216, 280, 324 }, shape = "door", pointer = "go",
          on_click = function() NB.walk("p5_museum", NB.WALK_MINUTES) end },
        { id = "path", label = "Coast path", rect = { 440, 234, 260, 288 }, shape = "exit", pointer = "go",
          when = function() return neo.flag.f_chart_solved end,
          on_click = function() NB.walk("p5_cove", NB.TRAIL_MINUTES) end },
        { id = "clock", label = "Church clock", rect = { 780, 198, 160, 144 }, shape = "clock",
          look = function() return "The church clock says " .. neo.clock.time() .. ". The opening's at five." end },
        { id = "gangway", label = "Gangway", rect = { 940, 540, 300, 79 }, shape = "exit",
          look = "The Aurora ends her run here. Nothing more to do aboard." },
    },
})

NB.scene("p5_cove", {
    title = "Skarsund (Sisters' Cove)",
    picture = "pictures/cove.png",
    description = "A cove of black rock and pale sand under two peaks, one a little taller. On a shelf of rock, a low cairn.",
    places = {
        { id = "peaks", label = "The peaks", rect = { 260, 18, 660, 270 }, shape = "panel",
          look = "Two peaks, the taller on the left. Exactly the drawing on the lid." },
        { id = "hole", label = "Flagpole hole", rect = { 60, 396, 140, 72 }, shape = "item", color = "stone",
          look = "A socket drilled in the headland rock. Where the hoist stood." },
        { id = "cairn", label = "Cairn", rect = { 780, 423, 220, 135 }, shape = "box", color = "stone",
          look = function()
              if neo.flag.f_tin_found then return "The cairn, its top stones set back as they were." end
              return "Old. Older than any trail marker."
          end,
          use = {
              item_knife = function()
                  if neo.flag.f_tin_found then return say("Nothing else in there. Just stones.") end
                  neo.flag.f_tin_found = true
                  say("The top stones lift. There's a tin in the middle. Rust-brown.")
                  neo.give("item_record_tin")
              end,
          } },
        { id = "back", label = "Path back", rect = { 20, 576, 240, 79 }, shape = "exit", draw = true, pointer = "go",
          on_click = function() NB.walk("p5_quay", NB.TRAIL_MINUTES) end },
    },
})

NB.scene("p5_museum", {
    title = "Kvalhamn Polar Museum",
    picture = function()
        if neo.flag.f_finale_done then return "pictures/museum_end.png" end
        return "pictures/museum.png"
    end,
    description = "A tall white hall with a ship's boat hung from the ceiling, and at the center an empty case under a spotlight.",
    places = {
        { id = "case", label = "Empty case", rect = { 540, 396, 200, 162 }, shape = "box", draw = true,
          look = "Waiting for the compass. Plate on, if the Line has its way." },
        NB.person("maren", "Maren", { 840, 306, 120, 288 }, "d5_maren_museum", function() return not neo.flag.f_tin_open end, "rose"),
        { id = "out", label = "Back to the quay", rect = { 40, 576, 320, 79 }, shape = "exit", draw = true, pointer = "go",
          when = function() return not neo.flag.f_tin_open end,
          on_click = function() NB.walk("p5_quay", NB.WALK_MINUTES) end },
    },
})
