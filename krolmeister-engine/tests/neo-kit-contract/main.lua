-- Part of the Krolmeister Project (2019-2026).
-- A test of the puzzle kit's contract: a base puzzle (`make`) with nothing of the base in it opens; a spot of the
-- maker's that latches takes clicks, holds and drags and stays down; another spot closes it solved. More panels open
-- puzzles for the rest of the contract: the Try part turned off, a definition kept as the maker's own table, `wrong`
-- and `solved` raised once each, a puzzle with no id or title, a hold that solves, the arcade in the menu, and a
-- preset given base keys of the maker's own, and the declared button face, inert parts and detaching.

-- Counts an event in the variables (`<event>s`).
local function watch(p, event)
    p.kit.on[event] = p.kit.on[event] or {}
    table.insert(p.kit.on[event], function() neo.var[event .. "s"] = (neo.var[event .. "s"] or 0) + 1 end)
end

-- A definition opened again from the same table: the maker's own, changed by the maker while it is open.
local KEPT = {
    id = "kept", title = "The maker's own table", wrong_text = "First words.",
    parts = { { id = "knob", x = 100, y = 200, w = 80, h = 80, color = "stone", label = "Knob" } },
    enter = function(p)
        neo.var.kept_enters = (neo.var.kept_enters or 0) + 1
    end,
    spots = {
        { id = "change", x = 300, y = 200, w = 120, h = 60, color = "red", label = "Change",
          act = function(p) end },
    },
}
KEPT.spots[1].act = function(p)
    neo.var.kept_same = (p.def == KEPT) and 1 or 0
    KEPT.wrong_text = "Changed words."
    p.wrong()
end

neo.scene("room", {
    description = "A test room: panels open base puzzles.",
    color = "night",
    places = {
        { id = "panel", label = "Panel", rect = { 200, 150, 200, 150 }, shape = "panel",
          on_click = function()
              neo.puzzle.make({ id = "empty", title = "An empty base puzzle",
                  spots = {
                      { id = "lamp", x = 100, y = 200, w = 80, h = 80, color = "yellow", press = "latch",
                        act = function() neo.var.lamp_clicks = (neo.var.lamp_clicks or 0) + 1 end },
                      { id = "done", x = 300, y = 200, w = 120, h = 60, color = "green", label = "Done",
                        act = function(p) p.solve() end },
                  } })
          end },
        { id = "try_on", label = "Try on", rect = { 10, 10, 80, 60 }, shape = "panel",
          on_click = function()
              neo.puzzle.make({ id = "try_on", title = "Judged on Try", check = "try",
                  parts = { { id = "sw", x = 100, y = 200, w = 80, h = 80, color = "stone", takes = { "toggle" } } },
                  goals = { kind = "values", parts = { sw = true } } })
          end },
        { id = "try_off", label = "Try off", rect = { 100, 10, 80, 60 }, shape = "panel",
          on_click = function()
              neo.puzzle.make({ id = "try_off", title = "Judged on Try, no Try part", check = "try", try = false,
                  parts = { { id = "sw", x = 100, y = 200, w = 80, h = 80, color = "stone", takes = { "toggle" } } },
                  goals = { kind = "values", parts = { sw = true } } })
          end },
        { id = "kept", label = "Kept", rect = { 190, 10, 80, 60 }, shape = "panel",
          on_click = function() neo.puzzle.make(KEPT) end },
        { id = "ends", label = "Ends", rect = { 280, 10, 80, 60 }, shape = "panel",
          on_click = function()
              neo.puzzle.make({ id = "ends", title = "Ends raised once", wrong_on = "press:trap",
                  enter = function(p) watch(p, "wrong") watch(p, "solved") end,
                  parts = { { id = "trap", x = 500, y = 200, w = 80, h = 80, color = "red", label = "Trap", takes = { "press" } } },
                  spots = {
                      { id = "no", x = 100, y = 200, w = 120, h = 60, color = "stone", label = "No",
                        act = function(p) p.wrong("Not that.") end },
                      { id = "yes", x = 300, y = 200, w = 120, h = 60, color = "green", label = "Yes",
                        act = function(p) p.solve() end },
                  } })
          end },
        { id = "nameless", label = "Nameless", rect = { 370, 10, 80, 60 }, shape = "panel",
          on_click = function()
              neo.puzzle.make({ hint_at_once = true, hints = { "A nameless hint." },
                  spots = { { id = "done", x = 300, y = 200, w = 120, h = 60, color = "green", label = "Done",
                              act = function(p) neo.var.nameless_kind = p.kind p.solve() end } } })
          end },
        { id = "hold", label = "Hold", rect = { 460, 10, 300, 120 }, shape = "panel",
          on_click = function()
              neo.var.hold_opens = (neo.var.hold_opens or 0) + 1
              neo.puzzle.make({ id = "held", title = "A hold that solves",
                  parts = { { id = "gauge", x = 460, y = 10, w = 300, h = 120, color = "stone", show = "value",
                              takes = { { take = "hold", rate = 1000 } } } },
                  goals = { kind = "values", parts = { gauge = 100 } } })
          end },
        { id = "joined", label = "Joined", rect = { 10, 400, 80, 60 }, shape = "panel",
          on_click = function()
              neo.puzzle.arcade_menu({ id = "joined", title = "A preset with the maker's own goals",
                  parts = { { id = "sw", x = 300, y = 300, w = 80, h = 80, color = "stone", label = "Switch" } },
                  takes = { { take = "toggle", parts = "sw" } },
                  goals = { kind = "values", parts = { sw = true } } })
          end },
        { id = "faces", label = "Faces", rect = { 100, 400, 80, 60 }, shape = "panel",
          on_click = function()
              local d = neo.puzzle.detach("arcade_menu", { id = "faces", title = "Detached" })
              neo.var.detached = (type(d.services) == "table" and d.services.arcade and d.title == "Detached") and 1 or 0
              neo.puzzle.make({ id = "faces", title = "A button face, inert",
                  parts = { { id = "btn", x = 300, y = 300, w = 120, h = 40, look_kind = "button_face", label = "Press",
                              inert = true },
                            { id = "plain", x = 300, y = 380, w = 120, h = 40, color = "stone" } } })
          end },
    },
})
