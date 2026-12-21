-- Part of the Krolmeister Project (2019-2026).
-- The test game of knowledge and documents: facts from the manifest and from Lua, learned at places, replies,
-- conversation parts and document spots; deductions made in the notebook; documents read from a place, an item and
-- the journal's list. Played by tests/play.txt; audited by tests/audit.txt.

neo.fact("met_at_nine", { text = "The baker met the clerk here at nine.", category = "clue", about = "clerk" })
neo.fact("motive_money", { text = "The clerk is short of money.", category = "motive", about = "clerk" })
neo.fact("clerk_took_key", { text = "The clerk took the key.", category = "conclusion" })
neo.fact("drawer_note", { text = "A note in the drawer: 'safe, 4-1-7'.", category = "clue", source = "the desk drawer" })
neo.fact("hidden_fact", { text = "Not in the notebook.", notebook = false })
neo.deduction("took_key", { from = { "deduction.lied", "key_missing" }, learn = "clerk_took_key",
    say = "He lied, and the key is gone. He took it.", set = { suspect_known = true } })
neo.deduction("auto_motive", { from = { "motive_money", "clerk_took_key" }, auto = true, text = "The clerk took the key for the money." })

neo.document("letter", {
    title = "A letter to the clerk", kind = "letter", paper = "cream",
    pages = {
        { heading = "Dear Tom,", text = "I saw you at the shop at nine on Friday, just as you said you'd be gone. The baker",
          spots = { { id = "nine", label = "at nine", rect = { 56, 110, 740, 100 }, learn = "met_at_nine" } } },
        { text = "PS: lock the safe this time.", read = "P.S. Lock the safe this time.",
          spots = { { id = "ps", rect = { 56, 56, 600, 80 }, set = { read_ps = true }, say = "Lock the safe, it says." } } },
    },
    on_close = function() neo.var.letter_closed = (neo.var.letter_closed or 0) + 1 end,
})
neo.document("clipping", { title = "A clipping", kind = "newspaper", pages = { { picture = "pictures/missing.png", read = "SHOP SAFE ROBBED, the clipping says." } }, keep = false })

neo.item("diary", { name = "Diary", icon = "book", read = "diary" })

neo.scene("office", {
    title = "The office", color = "slate", description = "A shop's back office.",
    places = {
        { id = "desk", label = "Letter on the desk", rect = { 100, 300, 220, 120 }, shape = "desk", read = "letter" },
        { id = "hook", label = "Key hook", rect = { 380, 120, 80, 120 }, shape = "panel", learn = "key_missing", look = "The hook is empty." },
        { id = "drawer", label = "Drawer", rect = { 380, 300, 160, 100 }, shape = "box", look = "A note.", learn = { "drawer_note", "hidden_fact" } },
        { id = "clipping", label = "Clipping", rect = { 600, 300, 120, 90 }, shape = "note", read = "clipping" },
        { id = "clerk", label = "The clerk", rect = { 800, 140, 160, 360 }, shape = "person", talk = "clerk" },
        { id = "board", label = "Pin board", rect = { 1000, 120, 160, 160 }, shape = "picture",
          on_click = function() neo.notebook({ layout = neo.var.board and "people" or "board" }) neo.var.board = not neo.var.board end },
        { id = "safe", label = "Safe", rect = { 1000, 380, 160, 160 }, shape = "safe",
          when = function() return neo.knows("clerk_took_key") end, on_click = function() neo.win("Case closed.") end },
    },
})

neo.conversation("clerk", {
    with = "clerk", start = "hello",
    nodes = {
        hello = { say = { "Can I help?" }, replies = {
            { "When did you leave on Friday?", once = true, learn = "clerk_says_ten", say = { "At ten. Ask anyone." } },
            { "What is in the safe?", go = "safe" },
            { "Goodbye.", done = true },
        } },
        safe = { say = { "The day's takings." }, learn = "key_missing", go = "hello" },
    },
})

neo.hints({ { when = function() return neo.deduced("took_key") end, text = "Open the safe." } })

neo.on_start(function() neo.give("diary") end)
