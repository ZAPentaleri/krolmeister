-- Part of the Krolmeister Project (2019-2026).
-- The test game of panoramas and models: a sphere with places by direction, a world layer and a screen layer; a
-- cube whose facings are directions, with a facing's rectangles standing where it looks; a cylinder all round and a
-- half strip with its yaw held in; a panorama with no picture (a sketch room); a box model read from OBJ, glTF and
-- GLB, with a part region seen only when turned over and a hidden part shown; an item looked at closely; a lens to
-- turn to the right side (the kit's turn_model). Played by tests/play.txt.

neo.item("box", { name = "Music box", icon = "box", look = "A little wooden music box.",
    inspect = { file = "models/box.obj", start = { yaw = 0, pitch = 0 },
        parts = { key = { visible = function() return neo.flag.key_shown == true end } },
        regions = {
            { id = "keyhole", label = "Keyhole", part = "keyhole", face = { 0, -1, 0 },
              on_click = function() neo.flag.found_keyhole = true neo.say("player", "A keyhole underneath!") end },
            { id = "crank", label = "Crank", part = "crank", look = "The winding crank.",
              on_click = function() neo.flag.wound = true neo.model("item:box"):show("key") neo.say("player", "It plays, and a key drops out.") end },
        } } })
neo.item("key", { name = "Key", icon = "key" })

neo.scene("gallery", {
    title = "The gallery", color = "sea",
    panorama = { picture = "pano/gallery.png", fov = 75, zoom = { min = 40, max = 75 }, step = 45 },
    places = {
        { id = "door", label = "Door", at = { yaw = 180, pitch = 0, w = 30, h = 50 }, shape = "door", go = "room" },
        { id = "scope", label = "Telescope", at = { 90, -5, 20, 25 }, look = "A ship on the horizon." ,
          on_click = function() neo.flag.saw_ship = true neo.say("player", "A ship!") end },
        { id = "lamp", label = "Lamp", dirs = { -12, -12, 12, -12, 12, -28, -12, -28 },
          on_click = function() neo.flag.lamp = true neo.say("player", "The lamp is lit.") end },
        { id = "hud", label = "Map", rect = { 1180, 20, 80, 60 }, on_click = function() neo.flag.map = true end },
    },
    layers = {
        { id = "gull", at = { yaw = 30, pitch = 25, w = 12, h = 8 }, picture = "pictures/gull.png" },
        { id = "haze", color = { 200, 210, 230 }, opacity = 0.15, clickthrough = true },
        { id = "turned", at = { yaw = -40, pitch = 20, w = 14, h = 10 }, picture = "pictures/gull.png", warp = { rotate = 30 } },
    },
})

neo.scene("room", {
    title = "The keeper's room", color = "sand",
    panorama = { picture = "pano/room.png", fov = 80 },
    facings = {
        { id = "north", yaw = 0, places = {
            { id = "window", label = "Window", rect = { 520, 160, 240, 200 }, look = "The sea." } } },
        { id = "east", yaw = 90, places = {
            { id = "table", label = "Table", rect = { 460, 420, 360, 120 }, take = "box", look = "A music box!" } } },
        { id = "south", yaw = 180, places = {
            { id = "door", label = "Door up", rect = { 540, 200, 200, 400 }, go = "gallery" },
            { id = "badge", label = "Badge", rect = { 1100, 40, 140, 60 }, screen = true, on_click = function() neo.flag.badge = true end } } },
        { id = "west", yaw = 270, on_enter = function() neo.var.west = (neo.var.west or 0) + 1 end, places = {
            { id = "shore_door", label = "To the shore", rect = { 540, 200, 200, 400 }, go = "shore" } } },
    },
    places = {
        { id = "store", label = "Store", rect = { 20, 640, 200, 60 }, go = "store" },
        { id = "lens", label = "Lens", at = { yaw = 45, pitch = -10, w = 14, h = 14 },
          puzzle = function() neo.puzzle.turn_model({ id = "lens", title = "The lens", model = "models/lens.gltf", face = { 1, 0, 0 },
              tolerance = 10, on_solve = function() neo.flag.lens = true end }) end },
    },
})

neo.scene("shore", {
    title = "The shore", color = "sand",
    panorama = { picture = "pano/shore.png", fov = 70 },
    places = {
        { id = "boat", label = "Boat", at = { yaw = -60, pitch = 2, w = 16, h = 14 }, on_click = function() neo.flag.boat = true end },
        { id = "strip", label = "Path", at = { yaw = 0, pitch = -10, w = 20, h = 10 }, go = "strip" },
    },
})

neo.scene("strip", {
    title = "A half view", color = "brick",
    panorama = { picture = "pano/strip.png", kind = "cylinder", range = { yaw_min = -90, yaw_max = 90 }, fov = 60 },
    places = { { id = "back", label = "Back", at = { yaw = 0, pitch = -15, w = 20, h = 10 }, go = "room" } },
})

neo.scene("store", {
    title = "The store room", color = "stone", description = "A cramped store room: shelves all round, a box model on a crate.",
    panorama = { fov = 80 },
    facings = { { id = "in", yaw = 0 }, { id = "out", yaw = 180 } },
    places = {
        { id = "crate", label = "Crate", at = { yaw = 0, pitch = -15, w = 30, h = 20 }, shape = "crate", go = "boxview" },
        { id = "exit", label = "Out", at = { yaw = 180, pitch = 0, w = 30, h = 50 }, shape = "door", go = "room" },
    },
})

neo.scene("boxview", {
    title = "The box", color = "night", back = "store",
    model = { file = "models/box.gltf", zoom = { 0.6, 3 },
        regions = {
            { id = "front", label = "Emblem", part = "body", at = { 0, 0, 0.35 }, radius = 0.2, face = { 0, 0, 1 },
              on_click = function() neo.flag.emblem = true end },
            { id = "keyhole", label = "Keyhole", part = "keyhole", face = { 0, -1, 0 }, on_click = function() neo.flag.gltf_keyhole = true end },
        } },
    places = { { id = "glb", label = "GLB", rect = { 1140, 20, 120, 50 }, go = "glbview" } },
})

neo.scene("glbview", {
    title = "The box again", color = "plum", back = "boxview",
    model = { file = "models/box.glb", drag = true,
        regions = { { id = "lid", label = "Lid", part = "lid", on_click = function() neo.flag.glb_lid = true end } } },
})
