-- Part of the Krolmeister Project (2019-2026). MIT license.
-- The Sealed Floor (Hotel Edelgrat): a Margo Ashby mystery, a NEO demo of the Krolmeister Project.
-- The scripts, by subject:
--   lib.lua           shared helpers: events, the camera, the journal, speaking tubes, the route marks
--   people.lua        the cast and the items
--   documents.lua     the papers Margo reads, and their sheet
--   scenes_hotel.lua  the hotel below the founder's floor, and outside
--   scenes_floor3.lua the sealed door, the founder's floor and the roof
--   puzzles.lua       the route locks, the roof, the drive gear, the re-enactment board, the evidence
--   act1.lua          the prologue and Saturday
--   act2.lua          Sunday's small hours
--   act3.lua          Sunday, and the ending
--   hints.lua         Grandpa Edmund's hints

neo.include("lib.lua")
neo.include("people.lua")
neo.include("documents.lua")
neo.include("scenes_hotel.lua")
neo.include("scenes_floor3.lua")
neo.include("puzzles.lua")
neo.include("act1.lua")
neo.include("act2.lua")
neo.include("act3.lua")
neo.include("hints.lua")

neo.on_start(function()
    neo.var.act = 0
    neo.give("camera")
    neo.timer.start("events", 150, 150)
end)
