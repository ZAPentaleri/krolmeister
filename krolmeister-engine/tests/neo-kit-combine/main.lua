-- Part of the Krolmeister Project (2019-2026).
-- A test of the kit's combination tables: base puzzles (`make`) with a `combine` effect. Elements put together in
-- two slots as soon as both are filled, each result kept on the shelf and used for the next, three steps to the
-- one wanted; the same with a wrong pair lost after two tries; and a mixer moved by its layout, three slots put
-- together by a Mix part, its result made in an output place; and the preset `combine` over the same effect (solved,
-- lost on a wrong try, and changed: three slots, a Mix part moved by the layout, an output place, a count goal).

local LOOKS = { fire = { color = "red" }, water = { color = "blue" }, earth = { color = "brown" }, air = { color = "sky" },
    lava = { color = "orange" }, stone = { color = "stone" }, sand = { color = "yellow" }, steam = { color = "slate" } }

local ELEMENTS = {
    { of = { "fire", "earth" }, gives = "lava" },
    { of = { "lava", "water" }, gives = "stone" },
    { of = { "stone", "air" }, gives = "sand", outcome = { flag = "sand_made" } },
    { of = { "water", "fire" }, gives = "steam" },
}

local function elements(id, more)
    local def = { id = id, title = "Elements",
        structures = { { kind = "slots", count = 2, y = 160 } },
        effects = { { kind = "combine", table = ELEMENTS, kinds = LOOKS, start = { "fire", "water", "earth", "air" },
            shelf = { x = 120, y = 360 }, miss = more and more.miss or "back", miss_text = "Nothing happens." } },
        goals = { kind = "found", kinds = { "sand" } } }
    for k, v in pairs(more or {}) do if k ~= "miss" then def[k] = v end end
    neo.puzzle.make(def)
end

local function mixer(id)
    neo.puzzle.make({ id = id, title = "Mixer",
        structures = { { kind = "slots", count = 3, y = 120 }, { kind = "slots", prefix = "out", count = 1, y = 260 } },
        parts = { { id = "mix", x = 620, y = 260, w = 100, h = 50, color = "brass", label = "Mix" } },
        takes = { { take = "press", parts = "mix" } },
        layout = { ["slot:1"] = { x = 60, y = 60 }, ["found:copper"] = { x = 600, y = 420 } },
        effects = { { kind = "combine", output = "out:1", full = false, on = { "press" }, from = "mix", keep = "open",
            start = { "copper", "tin", "fire" }, shelf = { x = 80, y = 420, size = 48 },
            table = { { of = { "copper", "tin" }, gives = "alloy" }, { of = { "tin", "fire", "copper" }, gives = "bronze" } } } },
        goals = { { kind = "found", kinds = { "bronze" } }, { kind = "combinations", at_least = 2 } } })
end

local places = {
    { "elements", function() elements("elements") end },
    { "elements_lose", function()
        elements("elements_lose", { miss = "wrong", lose = { tries = 2, outcome = { leave = true, flag = "spoiled" } } })
    end },
    { "mixer", function() mixer("mixer") end },
    { "preset", function()
        neo.puzzle.combine({ id = "preset", title = "Elements (preset)", table = ELEMENTS, kinds = LOOKS,
            start = { "fire", "water", "earth", "air" }, want = { "stone" }, shelf = { x = 120, y = 360 } })
    end },
    { "preset_lose", function()
        neo.puzzle.combine({ id = "preset_lose", title = "Elements (preset), lost", table = ELEMENTS, kinds = LOOKS,
            start = { "fire", "water", "earth", "air" }, want = { "stone" }, shelf = { x = 120, y = 360 }, miss = "wrong",
            miss_text = "Nothing happens.", keep = "none", lose = { tries = 1, outcome = { leave = true, flag = "fizzled" } } })
    end },
    { "preset_mix", function()
        neo.puzzle.combine({ id = "preset_mix", title = "Alloys (preset)", slots = 3, mix = true, output = true, keep = "open",
            mix_label = "Smelt", start = { "copper", "tin", "fire" }, shelf = { x = 80, y = 420, size = 48 },
            table = { { of = { "copper", "tin" }, gives = "alloy" }, { of = { "tin", "fire", "copper" }, gives = "bronze" } },
            count = 2, layout = { mix = { x = 640, y = 300 } } })
    end },
}

local list = {}
for i, pl in ipairs(places) do
    list[i] = { id = pl[1], label = pl[1], rect = { 20 + ((i - 1) % 4) * 190, 10 + math.floor((i - 1) / 4) * 36, 170, 30 },
        shape = "panel", on_click = pl[2] }
end

neo.scene("room", {
    description = "A test room: each panel opens a puzzle of the kit's combination tables.",
    color = "night",
    places = list,
})
