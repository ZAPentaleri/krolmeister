-- Part of the Krolmeister Project (2019-2026). MIT license.
-- The characters (their babble voices are in manifest.json) and the items.

neo.character("edmund", { name = "Grandpa Edmund", color = "orange", filter = "phone" })
neo.character("toby", { name = "Toby", color = "yellow", shape = "person" })
neo.character("toby_ic", { name = "Toby (intercom)", color = "yellow", filter = "intercom" })
neo.character("julian", { name = "Julian", color = "silver", shape = "person" })
neo.character("beatrice", { name = "Beatrice", color = "rose", shape = "person" })
neo.character("gus", { name = "Gus", color = "green", shape = "person" })
neo.character("odile", { name = "Odile", color = "plum", shape = "person" })

-- The one who gives hints: Toby on the intercom while the escape room runs, else Margo thinking it over.
local margo_voice = { pitch = 250, speed = 1.05, timbre = "bright", variation = 0.3 }
local toby_voice = { pitch = 215, speed = 1.25, timbre = "buzz", variation = 0.35 }
function L.toby_gives_hints()
    return neo.var.part == "act1" and neo.flag.room_started and not neo.flag.a1_escaped
end
neo.character("hint", setmetatable({}, {
    __index = function(_, key)
        local toby = L.toby_gives_hints()
        if key == "name" then return toby and "Toby (intercom)" or "Margo, thinking it over" end
        if key == "color" then return toby and "yellow" or "sky" end
        if key == "voice" then return toby and toby_voice or margo_voice end
        if key == "filter" then return toby and "intercom" or nil end
        return nil
    end,
}))

neo.item("camera", {
    name = "Camera", picture = "items/camera.png", icon = "photo",
    look = "My camera. Photos and video go straight into my journal.",
})
neo.item("phone", {
    name = "Phone", icon = "phone", color = "ink",
    -- (A look at the phone calls Grandpa; so does the phone used on anything in a scene.)
    look = function() L.call() end,
})
neo.item("room_key", {
    name = "Brass winding key", picture = "items/winding-key.png", icon = "key", color = "gold",
    look = "A shiny brass key. \"Room key No. 1\" is stamped on it. A prop.",
})
neo.item("patent_drawing", {
    name = "Patent drawing", picture = "items/drawing.png", icon = "paper",
    look = function() L.read("patent_drawing") end,
})
neo.item("crank", {
    name = "Crank handle", picture = "items/crank.png", icon = "tool", color = "brass",
    look = "A little brass crank with a wooden grip.",
})
neo.item("ada_photo_orig", {
    name = "Old photograph", picture = "items/old-photo.png", icon = "photo",
    look = "A girl at a workbench with a winged model. On the back: \"A.Q., the week before.\"",
})
neo.item("cam_orig", {
    name = "Brass cam", picture = "items/cam.png", icon = "coin",
    look = "A small brass cam with a notch. The paper says: \"For the Clerk's feet. Notch to the sun, or he walks in circles.\"",
})
neo.item("oldphoto_study", {
    name = "Study, 1912", picture = "items/old-study.png", icon = "photo",
    look = "The study in 1912: a narrow door right of the fireplace, under a carved owl.",
})
neo.item("oldphoto_kitchen", {
    name = "Kitchen, 1912", picture = "items/old-kitchen.png", icon = "photo",
    look = "The kitchen in 1912, with a small hatch beside the range.",
})
neo.item("oldphoto_lawn", {
    name = "The house, 1924", picture = "items/old-lawn.png", icon = "photo",
    look = "The house from the lawn in 1924. The gable window is open, and lit.",
})
neo.item("clerk_key", {
    name = "The Clerk's key", picture = "items/clerk-key.png", icon = "key", color = "steel",
    look = "A long iron key with a tag: CLERK.",
})
neo.item("cam", {
    name = "Brass cam", picture = "items/cam.png", icon = "coin",
    look = "The cam Julian took back. He dropped it on the study floor.",
})
neo.item("clerk", {
    name = "The Clerk", picture = "items/clerk.png", icon = "box",
    look = "Josiah's clockwork clerk, about as heavy as a full bag of flour. A stamp under his foot: 7 LB.",
})
