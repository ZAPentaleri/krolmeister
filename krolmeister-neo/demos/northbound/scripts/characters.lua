-- Part of the Krolmeister Project (2019-2026).
-- The Northbound Mail: the cast, each with a babble voice. Speeds are relative to NEO's (1 = about eighteen
-- letters a second); timbres are NEO's own (soft, reed, buzz, bright, breathy, hollow). Lines through the ship's
-- loudspeaker, a telephone or Margo's mobile use a voice filter, as their own "characters".

local function person(id, name, color, voice, filter)
    neo.character(id, { name = name, color = color, voice = voice, filter = filter, shape = "person" })
end

local EDMUND = { pitch = 125, speed = 0.8, timbre = "hollow", variation = 0.25 }
local TOVE = { pitch = 190, speed = 0.95, timbre = "bright", variation = 0.25 }
local MAREN = { pitch = 250, speed = 1.2, timbre = "breathy", variation = 0.35 }
local RUNA = { pitch = 210, speed = 0.85, timbre = "soft", variation = 0.4 }

person("edmund", "Edmund", "orange", EDMUND)
person("edmund_phone", "Edmund (phone)", "orange", EDMUND, "phone")
person("lidal", "Captain Lidal", "sky", { pitch = 95, speed = 0.65, timbre = "reed", variation = 0.25 })
person("tove", "Tove", "teal", TOVE)
person("tove_pa", "Loudspeaker", "teal", TOVE, "intercom")
person("maren", "Maren", "rose", MAREN)
person("maren_phone", "Maren (phone)", "rose", MAREN, "phone")
person("vestby", "Mr. Vestby", "silver", { pitch = 115, speed = 0.9, timbre = "buzz", variation = 0.2 })
person("eskil", "Eskil", "yellow", { pitch = 175, speed = 1.1, timbre = "bright", variation = 0.5 })
person("runa", "Runa", "green", RUNA)
person("runa_sung", "Runa (singing)", "green", { pitch = 220, speed = 0.55, timbre = "soft", variation = 0.6 })
person("dagny", "Dagny", "plum", { pitch = 240, speed = 1.05, timbre = "soft", variation = 0.35 })
person("felix", "Felix", "plum", { pitch = 140, speed = 0.95, timbre = "hollow", variation = 0.3 })
person("fenstad", "Dr. Fenstad", "blue", { pitch = 200, speed = 0.85, timbre = "bright", variation = 0.25 })
person("strand", "Mr. Strand", "brick", { pitch = 105, speed = 0.7, timbre = "reed", variation = 0.2 })
person("officer", "Officer of the watch", "steel", { pitch = 150, speed = 0.95, timbre = "bright", variation = 0.2 })
person("newsagent", "Newsagent", "sand", { pitch = 160, speed = 0.95, timbre = "hollow", variation = 0.3 })
person("postmistress", "Postmistress", "cream", { pitch = 220, speed = 0.8, timbre = "bright", variation = 0.3 })
person("ragna", "Ragna Rask (phone)", "red", { pitch = 185, speed = 0.85, timbre = "bright", variation = 0.2 }, "phone")
-- The narrator (no name, no voice) speaks for sounds and stage directions.
