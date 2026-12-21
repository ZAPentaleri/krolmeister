-- Part of the Krolmeister Project (2019-2026).
-- The Northbound Mail: what Margo carries. Her camera is not an item (it is always in her bag): photos go in the
-- journal and the casebook.

neo.item("item_pencil", { name = "Pencil", picture = "items/pencil.png", icon = "tool",
    look = "A soft pencil. For notes, mostly." })
neo.item("item_flagcard", { name = "Flag card", picture = "items/flagcard.png", icon = "card",
    look = "Eskil's card of the old coast pilot code. Twelve flags, twelve words. (The casebook has it written out.)" })
neo.item("item_dinnerphoto", { name = "Dagny's photos", picture = "items/dinnerphoto.png", icon = "photo",
    look = "Two photos Dagny sent to my camera: the captain's table at 21:02, and the stern at 21:10." })
neo.item("item_knife", { name = "Lidal's pocket knife", picture = "items/knife.png", icon = "tool",
    look = "Horn handle, worn smooth. \"The old tins rust shut,\" he said." })
neo.item("item_record_tin", { name = "The cairn tin", picture = "items/tin.png", icon = "box",
    look = function()
        if neo.flag.f_tin_open then return "A tobacco tin, rust-brown. Inside, a folded paper in oilcloth." end
        return "A tobacco tin, rust-brown, rusted shut."
    end,
    use = {
        item_knife = function()
            if neo.flag.f_tin_open then
                neo.say("player", "It's open. The record's safe in my bag.")
                return
            end
            NB.open_tin()
        end,
    } })

-- The tin opened with the knife: the cairn's record.
function NB.open_tin()
    neo.hand(false)
    neo.flag.f_tin_open = true
    neo.tasks.done("cove")
    neo.say("player", "It gives. Oilcloth, and a folded paper.")
    NB.photo("ph_record")
    neo.journal.add("cairn", "The cairn at Skarsund: Morkedal's record, signed by all eleven men.")
    NB.doc("record")
end
