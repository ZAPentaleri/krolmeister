-- Part of the Krolmeister Project (2019-2026). MIT license.
-- The Sealed Floor: the cast, their sketches, and the items. Names, caption colors and babble
-- voices are in the manifest; here, what the manifest cannot say: the phone's filter and shapes.

neo.character("edmund", { name = "Grandpa Edmund", color = "gold", filter = "phone", shape = "phone",
    voice = { pitch = 110, speed = 0.9, timbre = "soft", variation = 0.3 } })
neo.character("paula", { name = "Paula", color = "rose", shape = "person" })
neo.character("anselm", { name = "Dr. Vogt", color = "silver", shape = "person" })
neo.character("celeste", { name = "Celeste", color = "plum", shape = "person" })
neo.character("jonas", { name = "Jonas", color = "orange", shape = "person" })
neo.character("greta", { name = "Greta", color = "cream", shape = "person" })
neo.character("moser", { name = "Sgt. Moser", color = "teal", shape = "person" })
neo.character("all", { name = "Everyone", color = "sand", shape = "person" })

-- ── items ───────────────────────────────────────────────────────────────────
neo.item("camera", { name = "Margo's camera", picture = "items/camera.png", icon = "photo",
    look = "My camera. Hold it, then click whatever I want a photo of." })
neo.item("salt_sack", { name = "Sack of de-icing salt", picture = "items/salt.png", icon = "box",
    look = "Small, and heavier than it looks." })
neo.item("button_maren", { name = "Brass button", picture = "items/button.png", icon = "coin",
    look = "A bellboy's button, worn smooth: a bell over crossed keys." })
neo.item("pearl_earring", { name = "Pearl earring", picture = "items/earring.png", icon = "ring",
    look = "One pearl on a gold hook. Somebody will miss its twin." })
neo.item("spare_segment", { name = "Bull wheel segment", picture = "items/segment.png", icon = "tool",
    look = "A heavy arc of eight teeth, painted blue." })
neo.item("seat_key", { name = "Tiny brass key", icon = "key", color = "brass",
    look = "A tiny brass key on a faded ribbon. Fifty years round Greta's neck." })
neo.item("necklace", { name = "The Glacier Necklace", picture = "items/necklace.png", icon = "ring",
    look = "Sapphires like ice, in a chamois bag. A hundred years in the dark." })
