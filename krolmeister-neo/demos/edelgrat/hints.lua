-- Part of the Krolmeister Project (2019-2026). MIT license.
-- The Sealed Floor: hints, given by Grandpa Edmund on the phone (the manifest's hint_voice). Each comes in three steps
-- (a nudge, more, the answer); a puzzle that is open gives its own steps first (puzzles.lua).

local F = neo.flag
local A = E.act

neo.hints({
    { id = "prologue", when = function() return A() == 0 end, steps = {
        "Can't sleep either? Have a look out of the window, sweetheart.",
        "Something's going on down at the cable car. The window, Margo.",
        "Click the window in your room." } },

    -- Act 1
    { id = "t1", when = function() return A() == 1 and F.a1_announce and not F.a1_t1_done end, steps = {
        "Well, when I'm stuck I'd go and see the damage myself. Jonas is at the station.",
        "The station is out past the terrace. Talk to Jonas, then look at the gear.",
        "Hold your camera, then click the poker jammed in the drive gear. That's your evidence." } },
    { id = "t2", when = function() return A() == 1 and F.a1_announce and not F.a1_t2_done end, steps = {
        "Well, when I'm stuck I'd ask around. Everyone here has a version of 1926.",
        "Paula, Greta in Room 15 and Dr. Vogt in the library each know a piece of it.",
        "Ask Paula what happened in 1926, ask Greta what the founder was like, and ask Dr. Vogt what really happened." } },
    { id = "p1", when = function() return A() == 1 and F.a1_announce and not F.a1_p1_done end, steps = {
        "Well, when I'm stuck I'd remember: the old photos were taken from places you can still stand.",
        "The lobby photo looks down from the stairs; the dining one from the windows; the smoking room is the library now; the north face is outside.",
        "Photograph the four old photos in the display case, then use the camera on the main stair, the dining room windows, the library's card table and the terrace's north face spot." } },
    { id = "dinner", when = function() return A() == 1 and F.a1_evening and not F.a1_dinner_done end, steps = {
        "Dinner! Never investigate on an empty stomach.", "The dining room, Margo.", "Click the dinner table in the dining room." } },
    { id = "scratches", when = function() return A() == 1 and F.a1_dinner_done and not F.a1_scratches end, steps = {
        "Greta's by the fire, I hear. She looks like she has something to say.", "Talk to Greta in the lobby.", "Click Greta by the lobby fire." } },
    { id = "lock_ready", when = function() return A() == 1 and F.a1_scratches and not F.a1_lock_ready end, steps = {
        "Well, when I'm stuck I go back to the words. The will says \"as I marked it.\"",
        "Read the will in Paula's office, and both pages of her notebook in the display case. Paula will unlock it if you ask.",
        "Ask Paula about the will and the notebook; read the will copy, \"My marks\" and \"Up the Grat.\" Then go up to the sealed door." } },
    { id = "midnight", when = function() return A() == 1 and F.a1_lock_ready and not F.a1_midnight end, steps = {
        "It's nearly midnight. Where would everyone gather?",
        "The sealed door is at the top of the service stair, through the STAFF door.",
        "Take the STAFF door on the first floor, then go up to the top landing." } },

    -- Act 2
    { id = "t5", when = function() return A() == 2 and not F.a2_night and not F.a2_floor_read end, steps = {
        "\"Begin with the register,\" she wrote. A sensible woman.",
        "Her register is on the study desk. And look into every room on the floor.",
        "Read the register in the study, and visit the sitting room, bedroom and darkroom." } },
    { id = "letter6", when = function() return A() == 2 and F.a2_letter6_missing and not F.a2_letter6_back end, steps = {
        "A letter doesn't walk off by itself. Who's been at that desk?",
        "Dr. Vogt has been reading in the study all night.",
        "Talk to Dr. Vogt: it's in his jacket pocket." } },
    { id = "t6", when = function() return A() == 2 and not F.a2_night and not F.a2_archive_open end, steps = {
        "\"The day he left.\" Who left, and when? The timeline wall has dates.",
        "Her card for 21 January, in the AFTER column, describes her walk home.",
        "Left, water, straight, rest." } },
    { id = "letters", when = function() return A() == 2 and not F.a2_night and F.a2_archive_open and not F.a2_letter6_missing end, steps = {
        "Now the cupboard's open, read Felix's letters again. All of them.",
        "Count the letters in the bundle on the study desk.",
        "Read the letters on the study desk again." } },
    { id = "back_hall", when = function() return A() == 2 and not F.a2_night and F.a2_floor_read and F.a2_letter6_back end, steps = {
        "It's very late. Paula will want everyone out.", "Go back to the founder's hall.", "Go to the founder's hall." } },
    { id = "night", when = function() return F.a2_night and not F.a2_roof_done end, steps = {
        "A light on the top floor? The door's locked. There must be another way up.",
        "The service stair's outer door is unchained tonight. Greta says the founder walked the roof.",
        "Go through the STAFF door to the service stair, out of the outer stair door, and across the roof to the hatch." } },
    { id = "arrival", when = function() return F.a2_roof_done and not F.a2_night_done end, steps = {
        "Whoever it was, they were after something. Look around.",
        "Check the sitting room, and the timeline wall in the study.",
        "Go to the sitting room, then look at the study's timeline wall; then leave by the sealed door's latch." } },

    -- Act 3
    { id = "trust", when = function() return A() == 3 and not F.a3_paula_trust end, steps = {
        "Paula ought to know what you found up there.",
        "Show Paula what you found on the floor last night, and ask who's paying for it.",
        "Talk to Paula at the desk: tell her about the earring, then ask if anyone's paying her for the floor." } },
    { id = "t7", when = function() return A() == 3 and not F.a3_car_fixed and not F.a3_segment_given end, steps = {
        "Jonas wanted a second pair of hands today.",
        "Talk to Jonas at the station; he'll want a part off the shelf.",
        "Take WHEEL SEG. B, the blue one, from the parts shelf and use it on Jonas." } },
    { id = "p5", when = function() return A() == 3 and F.a3_segment_given and not F.a3_car_fixed end, steps = {
        "Count how far each white mark is from the top.",
        "The wheel's mark is only three teeth past the top going the other way. What about the others?",
        "Crank back three clicks, then pull the run lever." } },
    { id = "reenact_start", when = function() return A() == 3 and F.a3_car_fixed and not F.a3_reenact_started end, steps = {
        "Now you know the hotel and her margins. What about acting the night out?",
        "Ask Paula about re-enacting the night of the theft.",
        "Talk to Paula: \"I want to re-enact the night of the theft.\"" } },
    { id = "p6", when = function() return F.a3_reenact_started and not F.a3_reenact_done end, steps = {
        "Her margin says \"the other flag.\" What else rang from 21?",
        "Send something up from the suite and see where it stops, then time Aurelius's walk from the smoking room.",
        "Salt from the lodge into the suite's dumbwaiter, pull UP; see the bell board and the stair dial; time the walk from the card table to the top landing; compare her 06:10 photo at the window seat; then answer on the timeline wall." } },
    { id = "key", when = function() return F.a3_reenact_done and not F.a3_key_given end, steps = {
        "Somebody's been keeping a promise for fifty years.", "Greta, by the lobby fire.", "Talk to Greta in the lobby." } },
    { id = "seat", when = function() return F.a3_key_given and not F.a3_seat_opened end, steps = {
        "\"End with the seat.\"", "The window seat in the sitting room.", "Use the tiny brass key on the sitting room's window seat." } },
    { id = "p7", when = function() return F.a3_papers_burned and not F.a3_rescued end, steps = {
        "Air first. Then help.",
        "Lift, then push. Then the lodge tube.",
        "Click the sash handle, then the window; then whistle twice in the left tube." } },
    { id = "plates", when = function() return F.a3_rescued and not F.a3_plates_read end, steps = {
        "\"If my words burn, look at what I saw.\"", "Her darkroom. The plate box.", "Take the plates in the darkroom to the light box." } },
    { id = "necklace", when = function() return F.a3_rescued and not F.a3_necklace_found end, steps = {
        "She can't have walked out with it. Where would you hide something from a search?",
        "Check the bell board again, and the dumbwaiter dial.",
        "Look at the bell board in the lodge, then the papered rectangle in the dining room." } },
    { id = "car", when = function() return F.a3_plates_read and F.a3_necklace_found and not F.a3_car_arrives end, steps = {
        "Seven o'clock. Come and meet the car!", "The station, Margo.", "Go out to the station." } },
    { id = "final", when = function() return F.a3_car_arrives and not F.end_done end, steps = {
        "Show the sergeant what you've got.", "One piece of proof for each question.",
        "Suite 21's empty hook; the pearl earring; the recording of the fire; the glass plates." } },
})
