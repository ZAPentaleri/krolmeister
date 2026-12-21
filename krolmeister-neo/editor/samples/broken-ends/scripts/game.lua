-- Part of the Krolmeister Project (2019-2026).
-- Broken Ends: the hatch's lock, a puzzle made so that it cannot be solved. Each lever lets the other go as it is
-- pulled, and the hatch opens only with both pulled.
function open_hatch()
    neo.puzzle.custom({
        id = "hatch",
        title = "The hatch's levers",
        enter = function(p) p.state.a, p.state.b = false, false end,
        draw = function(p, draw)
            draw.text("Pull both levers, then open the hatch.", 40, 40, 560, 30, 20, "white", 0, true)
            draw.button("left", 120, 160, 160, 48, p.state.a and "Left: pulled" or "Left: up", function()
                p.state.a, p.state.b = not p.state.a, false
            end)
            draw.button("right", 360, 160, 160, 48, p.state.b and "Right: pulled" or "Right: up", function()
                p.state.b, p.state.a = not p.state.b, false
            end)
            draw.button("open", 240, 260, 160, 48, "Open the hatch", function()
                if p.state.a and p.state.b then p.solve() else neo.say("player", "It will not budge.") end
            end)
        end,
    })
end
