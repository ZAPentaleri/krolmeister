-- Part of the Krolmeister Project (2019-2026).
-- Babble voices and custom timbres (tests/voices.txt): the stock timbres, voices with a custom timbre of their own (from
-- neo.character and from the manifest), a custom timbre that spells out a stock one, and lines said in them.

neo.scene("hall", {
    title = "The hall",
    description = "A hall with a bell on the desk.",
    places = {
        { id = "bell", label = "Bell", shape = "item", rect = { 560, 300, 120, 80 },
          on_click = function()
              neo.say("singer", "La la la, the bell rings.")
              neo.say("clerk", "Coming!")
          end },
    },
})

-- The stock reed timbre, spelled out over another preset.
neo.character("reedcopy", { name = "Reed copy", voice = { pitch = 170, timbre = "soft",
    custom = { harmonics = { 1, 0, 1 / 3, 0, 1 / 5, 0, 1 / 7 }, tone = 0.8 } } })
-- The stock breathy timbre, spelled out over buzz, with every other setting at its stock value.
neo.character("breathcopy", { name = "Breath copy", voice = { pitch = 170, timbre = "buzz",
    custom = { harmonics = { 1 }, tone = 0.7, breath = 0.3, attack_ms = 6, fade_ms = 25, vowel_ms = 66, consonant_ms = 46,
        burst_ms = 12, burst_noise = 0.35, burst_tone = 0.5, consonant_level = 1 } } })
-- A timbre of its own: long vowels, soft consonants, a slow attack.
neo.character("singer", { name = "The singer", voice = { pitch = 260, timbre = "bright",
    custom = { vowel_ms = 132, consonant_ms = 40, attack_ms = 30, fade_ms = 60, consonant_level = 0.4, burst_ms = 0 } } })
-- Settings out of range are kept within it; a voice with no custom table is its preset.
neo.character("wild", { name = "Wild", voice = { pitch = 170, timbre = "soft",
    custom = { harmonics = { 9, -1 }, breath = 7, vowel_ms = 1, consonant_ms = 5000 } } })
