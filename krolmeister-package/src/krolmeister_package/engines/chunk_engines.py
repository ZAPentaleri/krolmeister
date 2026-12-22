# Part of the Krolmeister Project (2019-2026).
"""The forms of the games of chunk scripts (their records numbered), and what their programs' texts are found by;
see __init__.py."""

import struct

from krolmeister_extract import lzss
from krolmeister_extract.ciftree import CifTree


__all__ = ['UnknownEngine', '_CONDITION_ERROR', '_CONDITION_ORDER_TAIL', '_CONDITION_ORDER_HEAD',
           '_CONDITION_ERROR_WITH_ORDER', '_SOUND_LOAD_ERROR', '_EMPTY_SLOT', '_EMPTY_SLOT_CAPS',
           '_EMPTY_SLOT_CAPS_ENDING', '_FRAME_ANCHOR_ERROR', '_SOUND_OPEN_ERROR', '_PURSE_SIGN',
           '_SHARED_RECORD_TYPES', '_HOTSPOT_TYPE_POINTERS', '_classes_set_looks', '_classes_types', '_classes_pairs',
           '_classes_reordered', '_SMALL_UNITS', '_PUZZLES_SMALL_UNITS', '_PUZZLES_FULL_UNITS', '_TELEPHONE_CAPTIONS',
           '_TEXT_BOX_ERRORS', '_PLAIN_TEXT_BOX_ERRORS', '_SAVE_DATE', '_MULTI_EXEC', '_WRONG_SIZE',
           '_PROGRAM_ERROR_PLACES', '_MOVIE_MULTI_EXEC', '_TWO_CONVERSATIONS', '_ZONE_PLACES', '_FILE_CHECKS',
           '_REFERENCE', '_TIMER_SOUNDS', '_PROGRAM_ERROR_PANELS', '_PROGRAM_ERROR_CHARACTERS', '_DIALOGS', '_CLOCK',
           '_SCENE', '_NO_FILE', '_developer_texts', 'ENGINES', '_TYPES_READ_UNCHANGED', '_ty', '_kind_ar', '_helper',
           '_track', '_TY_SEVEN', '_TY_FIVE', '_TY_SIX', '_TY_SHORT_LONG', '_TY_KINDS', '_TY_VALUES',
           '_SCENE_CHANGE_TEXTS', '_MESSAGE_TEXTS', '_CURSOR_TEXTS', '_SAVE_NAME_TEXTS', '_type_texts', '_PANEL_TEXTS',
           '_READ_OUT_TEXTS', 'struct', 'lzss', 'CifTree']


class UnknownEngine(Exception):
    """The form of the installation's data could not be decided. The message says why."""


# ---------------------------------------------------------------- program texts: conditions, sounds, save slots, purse

# The message games 3 to 15 show before they end the program when a record's leftover is not whole 16-byte
# conditions (a form with five number places: the scene, the record's type, the conditions counted, the record's size
# and what its own data took), placed by its shape. The message box's caption is the program's application title:
# the framework's message box takes it from the application's name, which these programs leave to the framework, so
# it is the application-title entry of the program's string table (entry 0xE000; the framework would take the
# program's file name only if the entry were missing).
_CONDITION_ERROR = [{"shape": r"^[A-Za-z]+::[A-Za-z]+\(\) - [A-Z]+ - [^%]*(%d[^%]*){5}$", "names": ["invalid"]},
                    {"string_table": 0xE000, "names": ["caption"]}]

# (Games 3 to 9) The condition loader's messages on the conditions' order (each a form of three number places: the
# scene, the record's type and the conditions counted): an empty parenthesis, one around a single condition, two cursor
# conditions in a row; each placed by its shape (the words of its reason counted).
_CONDITION_ORDER_TAIL = r"! [A-Z]+ %d, [A-Z]+ [A-Z]+ [a-z]+ %d, [A-Z]+ [A-Z]+ = %d$"
_CONDITION_ORDER_HEAD = r"^[A-Za-z]+::[A-Za-z]+\(\) - [A-Z]+ - "
_CONDITION_ERROR_WITH_ORDER = _CONDITION_ERROR + [
    {"shape": _CONDITION_ORDER_HEAD + r"[A-Z][a-z]+ [a-z]+ [a-z]+" + _CONDITION_ORDER_TAIL, "names": ["empty_nest"]},
    {"shape": _CONDITION_ORDER_HEAD + r"[A-Z][a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+" + _CONDITION_ORDER_TAIL,
     "names": ["one_in_nest"]},
    {"shape": _CONDITION_ORDER_HEAD + r"[A-Z][a-z]+ [a-z]+ [a-z]+ [a-z]+! [A-Z][a-z]+'[a-z] [A-Z]+ [a-z]+ [a-z]+ [a-z]+" +
     _CONDITION_ORDER_TAIL, "names": ["two_cursors"]}]

# (Games 3 to 9) The sound loader's message when a sound's file will not open (a form of a number and two text
# places: the channel, the file and the sound system's error) and that error (four words, the first of two such texts of
# the sound system's error list that lie together), each placed by its shape.
_SOUND_LOAD_ERROR = [{"shape": r"^[A-Za-z]+::[A-Za-z]+\(\) - [a-z]+ %d [a-z]+, [a-z]+ %s, %s$", "names": ["load_error"]},
                     {"shape": r"^[A-Za-z]+\(\) - [A-Z][a-z]+ [a-z]+ [a-z]+ [a-z]+$", "names": ["open_error"],
                      "then": [r"^[A-Za-z]+\(\) - [A-Z][a-z]+ [a-z]+ [a-z]+ [a-z]+$"]}]

# (Games 2 to 9) The name a save slot holding no game shows (the program makes each missing slot's file with it
# as the game starts): three capitalized words, the text just after it all capitals (games 3 to 9: then the file
# ending's form). Games 7 to 9's programs lack it (game 7's is in its LOAD chunk).
_EMPTY_SLOT = {"shape": r"^[A-Z][a-z]+ [A-Z][a-z]+ [A-Z][a-z]+$", "names": ["empty"]}
_EMPTY_SLOT_CAPS = [dict(_EMPTY_SLOT, then=[r"^[A-Z]+$"])]
_EMPTY_SLOT_CAPS_ENDING = [dict(_EMPTY_SLOT, then=[r"^[A-Z]+$", r"^\.%s$"])]

# (Games 3 to 12) The frame-anchored sound's message when its play format is neither 1 nor 2 (a capitalized
# word, a dash, five words and the record's original name), placed by its shape.
_FRAME_ANCHOR_ERROR = [{"shape": r"^[A-Z]+ - [a-z]+ [A-Z][a-z]+[A-Z][a-z]+[A-Z][a-z]+ [a-z]+ [a-z]+ [A-Z]+(?:_[A-Z]+){4}$",
                        "names": ["frame_anchor_format"]}]

# (Games 1 and 2) The sound loader's error when a sound's file will not open, which their loader shows alone in the
# framework's box (four words, the last two of four letters each, of the sound shell's error list).
_SOUND_OPEN_ERROR = [{"shape": r"^[A-Za-z]+ - [A-Z][a-z]+ [a-z]+ [a-z]{4} [a-z]{4}\.$", "names": ["open_error"]}]

# (Games 12 to 15) The purse's sign and point: one byte that is neither a space, a letter, a digit, a point nor a
# quotation mark, then a point, alone in the program's data (bytes above 127 counted, for a sign of the code page).
_PURSE_SIGN = {"purse": [{"shape": r'^[^\x00-\x20".0-9A-Za-z]\.$', "names": ["sign_point"], "wide": True}]}

# ---------------------------------------------------------------- record types and pointer classes

# The record types that are the same in games 1 to 9, under the names the originals give them. Each form below
# takes these and adds or replaces its own.
_SHARED_RECORD_TYPES = {
    10: "scene-change:1fr",            # (HOT_1FR_SCENE_CHANGE: a scene change, the hotspot's frame and its rectangle)
    11: "scene-change:frames",         # (HOT_MULTIFRAME_SCENE_CHANGE: a scene change and hotspots on several frames)
    12: "scene-change",
    14: "scene-change:1fr",            # (HOT_1FR_EXITSCENE_CHANGE)
    100: "bump-clock",
    101: "save-continue",
    102: "main-rendering:off",
    103: "main-rendering:on",
    104: "timer:start",
    105: "timer:stop",
    106: "event-flags:hotspot",
    107: "event-flags",
    109: "lose-game",
    110: "push-scene",
    111: "pop-scene",
    112: "win-game",
    113: "difficulty",
    121: "remove-item",
}

# Games 1 to 9: which pointer each kind of scene-change record shows over its hotspot, by the record loaders' names
# for the types (HOT_1FR_EXIT, _FORWARD, _BACK, _UP, _DOWN, _LEFT, _RIGHT; HOT_MULTIFRAME_FORWARD, _UP, _DOWN). Type 25
# of games 7 to 9 names one of the one-frame types in its own data and shows that type's pointer.
_HOTSPOT_TYPE_POINTERS = {
    "10": "hotspot", "11": "hotspot", "14": "exit", "15": "forward", "16": "back", "17": "up", "18": "down",
    "19": "forward", "20": "up", "21": "down", "22": "left", "23": "right",
}

# What each pointer kind is for, by the classes every game shares (the modern view knows these and nothing of a game's
# own numbers; see Engine::pointerNow), the same names as the script engines' (`_SCRIPT_POINTERS`): "go:<way>" a move
# (forward, back, left, right, up, down, around (the turn back, the way out of a close-up), turn-left, turn-right, and
# for these games also any (a move with no one way)), "talk", "touch" (operate, use or press: an open or pointing hand,
# a puzzle's press arrow), "look" (the glass; lit over a thing), "arrow", "grab" (a hand holding), "rotate:<way>" (a
# puzzle's dial, turn-right or turn-left), "nudge" (a puzzle's direction arrows, with a way where they have one),
# "carry" (a puzzle's own shape), "pay" (a place that spends a resource) and "none" (no shape); and three of these
# games' own: "cant" (the locked hand), "camera" (a viewfinder) and "busy" (a waiting picture). Keys are kinds, or
# "kind.look" where a kind's two looks differ; the held item's pointer is "item" in every game. Each class follows the
# game's use of the kind (the records' hover pointers, the puzzles' pointers, the edges, the frame), else the pointer
# art.


def _classes_set_looks(looks):
    """Games V01, 1 and 2: the classes of set 0's looks (the other sets are the frame's arrow): plain and lit
    glass, the edges' turning look, the moving-on look, and game 2's fifth, the ripped letter's turn."""
    out = {"0": "look", "1": "look", "2": "go:any", "3": "go:around"}
    if looks >= 5:
        out["4"] = "rotate:turn-right"
    return out


def _classes_types(types):
    """Games 3 to 9: the classes of set 0's types (8 in game 3, 12 in games 4 and 5, 16 in game 6, 20 in games 7 to 9),
    as the hover gives them (the glass, lit (type 1) over any place but a scene change, the edges' move arrows or the
    glass of a way not to the side, the turn back over a scene change of the exit kind, the moves by their record
    types, the 360 turns at the edges of games 6 to 9, the puzzles' dials and their own shapes)."""
    out = {"0": "look", "1": "look", "2": "go:any", "3": "go:around", "4": "rotate:turn-right",
           "5": "rotate:turn-left", "6": "go:left", "7": "go:right"}
    if types >= 12:
        out.update({"8": "go:forward", "9": "go:back", "10": "go:up", "11": "go:down"})
    if types >= 16:
        out.update({"12": "go:turn-left", "13": "go:turn-right", "14": "go:turn-right", "15": "go:turn-left"})
    # (Games 7 to 9's own four, each game's own art, as their programs and data set them: game 8's piano names 17 and 19
    # over its keys, game 9's build puzzles 16 over a piece to take; game 7 sets none of them, nor any game 18.)
    if types >= 20:
        out.update({"16": "touch", "17": "touch", "18": "carry", "19": "touch"})
    return out


def _classes_pairs(game):
    """Games 10 to 12: 37 kinds of two looks (the glass, the hands, the speech mark, the arrow, the moves and turns, the
    puzzles' blue hands, dials and arrows, then each game's own puzzle shapes)."""
    out = {"0": "look", "1": "touch", "2": "cant", "3": "talk", "4": "arrow", "5": "go:around", "6": "go:left",
           "7": "go:right", "8": "go:forward", "9": "go:back", "10": "go:up", "11": "go:down",
           "12": "rotate:turn-right", "13": "rotate:turn-left", "14": "go:turn-left", "15": "go:turn-right",
           "16": "go:turn-left", "17": "go:turn-right", "18": "touch", "19": "grab", "20": "rotate:turn-right",
           "21": "rotate:turn-left", "22": "touch", "23": "nudge:up", "24": "nudge:down", "25": "nudge:left",
           "26": "nudge:right", "27": "touch", "28": "touch", "29": "touch", "35": "none", "36": "none"}
    # (Game 12, as its program sets them: 31 and the resource's number over a place that spends one of its three
    # resources, 34 while the mini golf's ball is aimed and rolling (the record's own pointer); 35 is never set.
    # Games 10 and 11: 31 is set by game 10's flag places, 34 by game 11's; 33 by neither.)
    if game == 12:
        out.update({"30": "grab", "31": "pay", "32": "pay", "33": "pay", "34": "carry", "35": "carry"})
    else:
        out.update({"30": "none", "31": "carry", "32": "grab", "33": "touch", "34": "carry"})
    return out


def _classes_reordered(form):
    """Games 13 to 18: the table laid out anew (45 kinds in games 13 to 15, 54 in 16 and 17, 46 in 18)."""
    out = {"0": "look", "1": "touch", "2": "cant", "3": "touch", "4": "touch", "5": "talk", "6": "go:up",
           "7": "go:down", "8": "go:left", "9": "go:right", "10": "go:back", "11": "go:left", "12": "go:forward",
           "13": "go:right", "14": "arrow", "15": "rotate:turn-right", "16": "rotate:turn-left",
           "17": "go:turn-right", "18": "go:turn-left", "19": "go:around", "20": "go:turn-right",
           "21": "go:turn-left", "22": "none", "23": "none", "24": "none", "25": "rotate:turn-right",
           "26": "rotate:turn-left", "27": "touch", "28": "grab", "29": "touch", "30": "nudge:up", "31": "nudge:down",
           "32": "nudge:left", "33": "nudge:right", "34": "touch"}
    out.update({str(k): "none" for k in range(35, 45)})
    if form in ("phone_camera", "standalone_camera"):
        out["24"] = "camera"  # (the viewfinder's pointer, an empty shape: game 13's phone camera, game 14's camera)
    if form in ("two_characters", "interface_panels"):
        # (The currency's coin six times: 35 and the resource's number is the pointer over a place that spends that
        # resource, as the programs set it; 24 is never set.)
        out.update({str(k): "pay" for k in (24, 35, 36, 37, 38, 39)})
    if form == "standalone_camera":
        # (Game 14: the same, 35 and the resource's number over a place that spends it when
        # the record asks for the resource's own pointer; 153 places of game 14 so name 35, none another resource.)
        out.update({str(k): "pay" for k in (35, 36, 37, 38, 39)})
    if form in ("interface_panels", "character_boot_files"):
        out.update({"45": "look", "46": "touch", "47": "cant", "48": "touch", "49": "talk", "50": "none"})
    if form == "interface_panels":
        out.update({"51": "go:up", "51.1": "go:down", "52": "go:left", "52.1": "go:right", "53": "go:back",
                    "53.1": "go:left"})
    if form in ("character_boot_files", "flat_archive"):
        out.update({str(k): "nudge" for k in (35, 36, 37, 38)})
        out["40"] = "touch"
    if form == "character_boot_files":
        out.update({"51": "nudge", "52": "go:up", "52.1": "go:down", "53": "none"})
    if form == "flat_archive":
        out.update({"24": "touch", "39": "touch", "41": "touch", "42": "touch", "43": "touch", "45": "look"})
    return out

# ---------------------------------------------------------------- record units and puzzle outcomes

# Games 1 and 2 read their records in smaller units than every later engine: a name is 10 bytes, a scene change 8
# (scene, frame, vertical offset, sound-continues: no listener vector), a condition after a record's own data 12, a
# sound description 34 (a 10-byte name and 24 bytes) (the same in every record of games 1 and 2). An outcome is then the
# scene change, a word and the flag: 13 bytes.
_SMALL_UNITS = {"name": 10, "scene_change": 8, "condition": 12, "sound": 34, "outcome": 13}

# Where the puzzles of games 1 and 2 keep their outcomes (offsets into the record's own data, in the units above),
# each layout summed to the size of the record's data the games load.
_PUZZLES_SMALL_UNITS = {
    "ordering/map-screen": {"solved_at": 543, "exit_at": 592},
    "rotating-lock/map-screen": {"solved_at": 598, "exit_at": 647},
    "lever": {"solved_at": 324, "exit_at": 373},
    "telephone/map-screen": {"exit_at": 1132},
    "slider": {"solved_at": 1272, "exit_at": 1319},
    "password/map-screen": {"solved_at": 92, "exit_at": 186},
    "sound-equalizer": {},
    "tower": {"exit_at": 2101},
    "bomb": {"solved_at": 484},
    "ripped-letter/title-strings": {"solved_at": 1024, "exit_at": 1071},
    "override-lock": {"solved_at": 883, "exit_at": 930},
    "riddle": {"solved_at": 124, "exit_at": 171},
}

# The same for games 3 to 9 (25-byte outcomes), each layout summed to the size the games load; the telephone's outcomes
# hold a word for the flag's value, 26 bytes.
_PUZZLES_FULL_UNITS = {
    "ordering/title-strings": {"solved_at": 581, "exit_at": 657},
    "rotating-lock/title-strings": {"solved_at": 636, "exit_at": 712},
    "telephone/title-strings": {"exit_at": 1533},
    "slider": {"solved_at": 1310, "exit_at": 1384},
    "slider/index-table": {"solved_at": 1383, "exit_at": 1457},
    "password/title-strings": {"solved_at": 92, "exit_at": 240},
    "password:answer-lists/title-strings": {"solved_at": 256, "exit_at": 404},
    "password": {"solved_at": 386, "exit_at": 534},
    "set-clock/title-strings": {"solved_at": 660, "exit_at": 736},
    "ripped-letter/title-strings": {"solved_at": 1092, "exit_at": 1166},
    "ripped-letter:grid-bytes/title-strings": {"solved_at": 1094, "exit_at": 1168},
    "ripped-letter/index-table": {"solved_at": 1329, "exit_at": 1403},
    "ripped-letter:word-arrays/index-table": {},
    "ripped-letter": {"solved_at": 1612, "exit_at": 1686},
    "override-lock": {"solved_at": 936, "exit_at": 1010},
    "raycast": {"solved_at": 124},
    "tangram": {"solved_at": 711, "exit_at": 785},
    "ordering:piano/title-strings": {"solved_at": 836, "exit_at": 912},
    "ordering:piano/index-table": {"solved_at": 1367, "exit_at": 1443},
    "turning": {"solved_at": 810, "exit_at": 886},
    "safe-dial:ten-positions/title-strings": {"solved_at": 862, "exit_at": 938},
    "safe-dial/title-strings": {"solved_at": 866, "exit_at": 942},
    "collision/title-strings": {"solved_at": 557, "exit_at": 633},
    "ordering:order-items": {"solved_at": 1276, "exit_at": 1352},
    "collision:tile-move/title-strings": {"solved_at": 380, "exit_at": 456},
    "collision:tile-move/index-table": {"solved_at": 661, "exit_at": 737},
    "ordering:keypad/title-strings": {"solved_at": 1110, "exit_at": 1186},
    "ordering:keypad/index-table": {"solved_at": 151, "exit_at": 227},
    "ordering:grid-keypad/index-table": {"solved_at": 151, "exit_at": 227},
    "maze-chase/title-strings": {"solved_at": 549, "exit_at": 625},
    "peephole": {"exit_at": 309},
    "bul/index-table": {"solved_at": 1521, "exit_at": 1597},
    "bball": {"exit_at": 594},
    "two-dial/index-table": {"solved_at": 849, "exit_at": 925},
    "two-dial:solved-flag/index-table": {"solved_at": 849, "exit_at": 925},
    "ham-radio": {"solved_at": 3699, "exit_at": 3907},
    "assembly": {"solved_at": 3014, "exit_at": 3288},
    "cube": {"solved_at": 974, "exit_at": 1046},
    "spigot": {"solved_at": 2890, "exit_at": 2966},
    "match": {"solved_at": 1917},
    "cutting": {}, "arcade": {}, "telephone:send-key/index-table": {}, "quiz:fixed-boxes/index-table": {}, "quiz/index-table": {}, "angle-toss": {},
    "sound-match": {}, "one-build/index-table": {}, "multi-build/index-table": {}, "whale-survivor": {}, "memory/index-table": {},
}

# ---------------------------------------------------------------- program texts: text boxes, errors, developer mode

# The telephones' captions in games 3 to 11 (a word, three dots and the text box's marks for a line's end and
# the text's end), placed by their shape (see "program_texts_by_place" in "arx_scripts").
_TELEPHONE_CAPTIONS = {"shape": r"^[a-z]+\.{3}<n><e>$", "names": ["ringing"]}

# The early text box's errors (game V01, games 1 and 2), each shown in the framework's box captioned as the condition
# box is, whatever DebugOutput says, then the program ends. A conversation's writer's four: the caption's begin mark
# missing, its end mark missing, the page overrun at the end and on a new line; each program names its own writer in
# them. The other records' writer's three (the text box record, the telephone, game 1's hints, game 2's riddle): a run
# of words wider than the line, the page overrun, and a tab's spaces wider than the line.
_TEXT_BOX_ERRORS = [
    {"shape": r"^[A-Za-z]+\(\) [A-Z]+ - [A-Z][a-z]+ [a-z]+ [a-z]+ [A-Z][a-z]+ [A-Z][a-z]+ [A-Z]+ [a-z]+ <[a-z]> "
              r"[a-z]+ [A-Z][a-z]+ [A-Z][a-z]+ [a-z]+ [a-z]+$", "names": ["no_begin"]},
    {"shape": r"^[A-Za-z]+\(\)  [A-Z]+ - [A-Z][a-z]+ [a-z]+ [a-z]+ [A-Z][a-z]+ [A-Z][a-z]+ [A-Z]+ [a-z]+ <[a-z]> "
              r"[a-z]+ [A-Z][a-z]+ [A-Z][a-z]+ [a-z]+ [a-z]+$", "names": ["no_end"]},
    {"shape": r"^[A-Za-z]+\(\)  [A-Z]+ - [a-z]+ [a-z]+ [A-Z]+ [a-z]+ [a-z]+ [a-z]+ - [a-z]+ [a-z]+ [a-z]+!$",
     "names": ["page_full"]},
    {"shape": r"^[A-Za-z]+\(\) - [A-Z]+ - [a-z]+ [a-z]+ [A-Z]+ [a-z]+ [a-z]+ [a-z]+ - [a-z]+ [a-z]+ [a-z]+!$",
     "names": ["line_full"]},
]
_PLAIN_TEXT_BOX_ERRORS = [
    {"shape": r"^[A-Z]+ - [a-z]+ [a-z]+ [A-Z]+ [a-z]+ [a-z]+: %s$", "names": ["too_wide"]},
    {"shape": r"^[A-Z]+ - [a-z]+ [a-z]+ [A-Z]+ [a-z]+ [a-z]+ [a-z]+ - [a-z]+ [a-z]+ [a-z]+!$", "names": ["too_long"]},
    {"shape": r"^[A-Z]+ - [a-z]+ [a-z]+ [A-Z]+ [a-z]+ [a-z]+ [a-z]+ [A-Z]+: %s$", "names": ["too_wide_tab"]},
]

# The load box's forms for a saved game's date and time in games 16 to 18 (the system's date and time pictures
# the program hands to its date and time writers), each placed by its shape.
_SAVE_DATE = [{"shape": r"^[A-Za-z]/[A-Za-z]/[a-z]{2}$", "names": ["date"]},
              {"shape": r"^ [a-z]:[a-z]{2} [a-z]{2}$", "names": ["time"]}]

# The error routine's message box of games 16 and 17, shown when the makers' DebugOutput setting is on: the text's
# parts and the box's two captions (a warning, a fatal error), which lie in a row with the test mode's closing line
# between; in 17 also the form of each stream's entry in the text's scene list, the word for a stream with no scene
# yet before it and the marks trimmed from the list's end after it. Each placed by its shape (line breaks counted as
# part of a text). Also the errors and modules of the places Krolmeister ends or warns at: the record loader's warning
# for a record whose reading does not take its own data exactly, and its module after it; the saved-game loader's
# fatal error for a save it cannot read, and its module after it (placed by the two texts after the error). Also the
# record runner's warning for a record set to run more than once whose kind cannot run again, and its module after it
# (games 16, 17 and 18).
_MULTI_EXEC = {"shape": r"^[A-Z][a-z]+-[a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [A-Z][a-z]+ [A-Z][a-z]+ [a-z]+ \"%s\"$",
               "names": ["multi_exec"], "trail": ["ar_record_module"]}
_WRONG_SIZE = {"shape": r"^[A-Z][A-Za-z ]+\"%s\"[a-z ]+; [a-z ]+%d [a-z ]+%d [a-z ]+$",
               "names": ["wrong_size"], "trail": ["ar_module"]}
_PROGRAM_ERROR_PLACES = [_WRONG_SIZE,
                         {"shape": r"^[A-Z][a-z]+ [a-z]+ [a-z]+ [a-z]+$", "names": ["corrupted"], "trail": ["load_module"],
                          "then": [r"^[A-Z]+[a-z]+[A-Z][a-z]+::[A-Z][a-z]+[A-Z][a-z]+$",
                                   r"^[A-Z][a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+$"]},
                         _MULTI_EXEC]
# The film records' warning of games 14 and 15, for a film record set to run more than once (it is run once, its film
# played round and round); the program shows it only with a makers' switch on.
_MOVIE_MULTI_EXEC = {"shape": r"^[A-Z][a-z]+[A-Z][a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [A-Z][a-z]+ [A-Z]+[a-z]\.  "
                              r"[A-Z][a-z]+ [a-z]+ [a-z]+[A-Z][a-z]+ [a-z]+\.$",
                     "names": ["movie_multi_exec"]}
# (Games 12 to 15) The record table's end: its words when a scene's record finds the table full (the scene's number
# in it), and the general failure's words the program shows before them, the next text.
_TOO_MANY_RECORDS = {"shape": r"^: [A-Z][a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ %d$", "names": ["too_many_records"],
                     "lead": [], "trail": ["general_failure"]}
# Game 13's warning for a conversation record that starts while another conversation is up (the record is ended
# unsaid); the program shows it only with the makers' DebugOutput switch on, the scene's number in it.
_TWO_CONVERSATIONS = {"shape": r"^[A-Z][a-z]+: [A-Z][a-z]+ [a-z]+ [a-z]+ \d [a-z]+ [a-z]+ [a-z]+ %d\.  [A-Z][a-z]+ [a-z]+ [a-z]+ "
                               r"[a-z]+ [a-z]+ [a-z]+\.$",
                      "names": ["two_conversations"]}
# The record readers' data checks of games 16 and 17, each a warning with its module after it (see
# ReadWarning in the engine): the zone loader's (an outline picture with an empty area; its module follows the
# warning for a zone of no kind), the game timer's (too many sounds, its module, too many flags, 17: a flag of the
# generic range, a command of no kind), the value test's kind and the multiple pointer's item named twice (each with
# its module after it, placed by it), and 17's film command list; game 16's also: the damage zone's two the wrong way
# round, the picture zone's sizes, the blocking zone's outline, the turned picture's empty area, the obstacle list's
# sum, the alarm clock's remark (a module with no error), the pop with nothing pushed, and the program's form of a
# rectangle. The zone makers' checks and the rectangle's form apply to game 17 too, beside the scene manager's refusals
# and game 16's fox and geese checks.
_ZONE_PLACES = [
    {"shape": r"^[A-Z][a-z]+ [A-Z][a-z]+ [A-Z][a-z]+ [A-Z]+ %s [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+\.  [A-Z][a-z]+ [a-z]+ "
              r"[a-z]+ [a-z] [a-z]+ [a-z]+ [a-z]+ [a-z]+ [A-Z]+\.$", "names": ["zone_empty_area"]},
    {"shape": r"^[A-Z][a-z]+ [A-Z][a-z]+[A-Z][a-z]+ [a-z]+ [a-z]+ %d [a-z]+\.$", "names": ["zone_kind"],
     "trail": ["zone_module"]},
    {"shape": r"^[A-Z][a-z]+ [a-z]+ [a-z]+ [a-z]+$", "names": ["value_kind"], "trail": ["value_module"],
     "then": [r"^[A-Z]+_[A-Z]+_[A-Z]+$"]},
    # (The zone makers' checks, the same in games 16 and 17.)
    {"shape": r"^[A-Z][a-z]+ [A-Z][a-z]+ [A-Z][a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+$",
     "names": ["damage_reversed"], "trail": ["damage_module"]},
    {"shape": r"^[A-Z][a-z]+ [a-z]+ [A-Z][a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ %s\.\r\n "
              r"[A-Z][a-z]+: %s\r\n[A-Z][a-z]+: %s$", "names": ["overlay_size"], "trail": ["overlay_module"], "breaks": True},
    {"shape": r"^[A-Z][a-z]+ [A-Z][a-z]+ [a-z]+ [a-z]+ [a-z]+ [A-Z]+ [a-z]+\.\r\n[A-Z][a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ "
              r"\(%s\),\r\n[a-z]+ [a-z]+ [a-z]+ [A-Z]+ [a-z]+ [a-z]+ [a-z]+ [A-Z][a-z]+ [A-Z][a-z]+\.\r\n\r\n[A-Z][a-z]+ "
              r"[a-z]+ [a-z]+ [A-Z]+ [a-z]+ \(%s\)\.$", "names": ["block_outline"], "trail": ["block_module"], "breaks": True},
    {"shape": r"^[A-Z][a-z]+ [a-z]+ [a-z] [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+\.  [A-Z][a-z]+ "
              r"[a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+$", "names": ["pointer_area"],
     "trail": ["pointer_module"]},
    {"shape": r"^\(%d, %d, %d, %d\) - %d x %d$", "names": ["rect"]},
    # (The scene manager's module for a change refused, placed after the record loader's unknown type.)
    {"shape": r"^[A-Z][a-z]+ [A-Z]+ [a-z]+ %d$", "names": ["ar_type"], "trail": ["scene_change_module"]}]
# The error routine's file checks of games 16 and 17, each placed by its shape: the UI control record's text
# not in the text tables and its module after it; the scene file's include not opened (its words lie after the warning
# of a file included twice: the include's "in" piece, its "could not open" piece, its module); the background
# loader's module, then its wrong-size form and its 32-bit form; the pointer setters' forms (the place's pointer, its
# module, the interface's pointer, the inventory's pointer and its module); the interface manager's refused action
# (its words, the name's form, its module).
_FILE_CHECKS = [
    {"shape": r"^[A-Z][a-z]+ [a-z]+ [a-z]+ [a-z]+ %s [a-z]+ [a-z]+\.[a-z]+ [a-z]+ [a-z]+\.[a-z]+$",
     "names": ["control_reference_missing"], "trail": ["control_module"]},
    {"shape": r"^[A-Z][a-z]+ [a-z]+ %s [a-z]+ %s, [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+\.$",
     "names": ["include_twice"], "trail": ["include_in", "include_open", "include_module"]},
    {"shape": r"^[A-Z][a-z]+ [a-z]+ %s [a-z]+ [a-z]+ [a-z]+ [a-z]+; [a-z]+ \(%dx%d\)$", "names": ["background_size"],
     "lead": ["background_module"], "trail": ["background_alpha"]},
    {"shape": r"^[A-Z][a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ %d, [a-z]+ [a-z]+ [a-z]+ [a-z] [a-z]+ [a-z]+ [a-z]+\.$",
     "names": ["cursor_invalid"],
     "trail": ["cursor_module", "ui_cursor_invalid", "inventory_cursor_invalid", "inventory_cursor_module"]},
    {"shape": r"^[A-Z][a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ $", "names": ["invalid_action"],
     "trail": ["quoted", "ui_manager_module"], "then": [r"^\"%s\"$"]}]
# The journal and task list loaders' reference not in the text tables: game 16's one module for both, game 17's
# journal module then its task list's.
_REFERENCE = r"^[A-Z][a-z]+ %s [a-z]+ [a-z]+ [a-z]+ [a-z]+\.[a-z]+ [a-z]+ [a-z]+\.[a-z]+$"
_TIMER_SOUNDS = r"^[A-Z][a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [A-Z]+; [a-z]+ [a-z]+ 3\.  [A-Z][a-z]+ [A-Z][a-z]+ [A-Z]+\.$"
_PROGRAM_ERROR_PANELS = [{"shape": r"^[A-Z][a-z]+: %d\r\n\r\n$", "names": ["scene"], "breaks": True,
                      "trail": ["error", "module", None, "warning", "fatal"]}] + _PROGRAM_ERROR_PLACES + _ZONE_PLACES + [
    {"shape": _TIMER_SOUNDS, "names": ["timer_sounds"], "trail": ["timer_module", "timer_flags", "timer_command"]},
    # The scene manager's refusals: a frame above 20 (its word before the form), then the scene loader's missing
    # file and its module; and the fox and geese's loaders' checks: the board's count of places and its module, no
    # fox, more than one, too few geese, then a goal with no place, the goals' module, two goals on one place.
    {"shape": r"^%d\.  [A-Z][a-z]+ [a-z]+ [a-z]+ [a-z]+ %d\.$", "names": ["frame_form"], "lead": ["frame_word"],
     "trail": ["scene_missing", "scene_loader_module"]},
    {"shape": r"^[A-Z][a-z]+ [a-z]+ [a-z]+ [a-z]+ [A-Z]+s [a-z]+ [a-z]+ [a-z]+ [a-z]+ \(33 [a-z]+\)$",
     "names": ["board_rects"],
     "trail": ["board_module", "fox_none", "fox_many", "geese_few", "goal_no_place", "goal_module", "goal_twice"]},
    {"shape": r"^[A-Z][a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ 100$", "names": ["zone_total"],
     "trail": ["zone_list_module"]},
    {"shape": r"^[A-Z][a-z] [a-z]+ [a-z]+ [a-z]+ [a-z]+, [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ \"\" [a-z]+ [a-z]+ [a-z]+ "
              r"[a-z]+ [a-z]+ [A-Z_]+$", "names": ["alarm_clock"]},
    {"shape": r"^[A-Z][a-z]+ [a-z]+ [a-z]+ [a-z] [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+$", "names": ["pop_empty"],
     "trail": ["pop_module"]}] + _FILE_CHECKS + [
    {"shape": _REFERENCE, "names": ["reference_missing"], "trail": ["journal_module"]},
    # The wolf commands' button not copied from its template, and its module after it.
    {"shape": r"^[A-Z][a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+$", "names": ["button_template"],
     "trail": ["buttons_module"], "then": [r"^[A-Z][a-z]+ [A-Z][a-z]+$"]}]
_PROGRAM_ERROR_CHARACTERS = [{"shape": r"^\r\n[A-Z][a-z]+: $", "names": ["scenes"], "breaks": True,
                      "lead": ["error", "module"], "trail": [None, "warning", "fatal"]},
                     {"shape": r"^%s:%s, $", "names": ["scene_entry"], "lead": ["no_scene"], "trail": ["entry_end"]}
                     ] + _PROGRAM_ERROR_PLACES + _ZONE_PLACES + [
    {"shape": _TIMER_SOUNDS, "names": ["timer_sounds"],
     "trail": ["timer_module", "timer_flags", "timer_generic", "timer_command"]},
    {"shape": r"^[A-Z][a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+$", "names": ["item_twice"],
     "trail": ["item_twice_module"], "then": [r"^[A-Z][a-z]+[A-Z][a-z]+$"]},
    {"shape": r"^[A-Z][a-z]+ [A-Z]+_[A-Z]+_[A-Z]+ [a-z]+ [a-z]+ [a-z] [a-z]+ [a-z]+ [a-z]+$", "names": ["movie_list"],
     "trail": ["movie_list_module"]},
    # The scene manager's refusals: a frame above 20 (its word before the form, the scene by name), then the
    # missing scene file's form; the scene loader's module, after the warning of a scene on two streams.
    {"shape": r"^%d\.  [A-Z][a-z]+ [a-z]+ [a-z]+ [a-z]+ %s\.$", "names": ["frame_form"], "lead": ["frame_word"],
     "trail": ["scene_missing"]},
    {"shape": r"^[A-Z][a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ \(%s\) [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ - [a-z]+ %s [a-z]+ %s$",
     "names": ["streams_twice"], "trail": ["scene_loader_module"]}] + _FILE_CHECKS + [
    {"shape": _REFERENCE, "names": ["reference_missing"], "trail": ["journal_module", "tasklist_module"]},
    # Game 17's own: a collection named by an edit or a check that is not made (the words after its name), the
    # player switch's missing chunk (its module), and the switch's interface not loaded with its module before it.
    {"shape": r"^: [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+$", "names": ["collection_add_missing"]},
    {"shape": r"^: [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+$", "names": ["collection_check_missing"]},
    {"shape": r"^[A-Z][a-z]+ [A-Z][a-z]+ $", "names": ["missing_chunk"], "then": [r"^[A-Z]{4}$"]},
    {"shape": r"^[A-Z][a-z]+ [a-z]+ [a-z]+ [A-Z]+ [a-z]+ [a-z]+ %s [a-z]+ [a-z]+ %s [a-z]+ [a-z]+ %s$",
     "names": ["player_ui"], "lead": ["player_module"]},
    # The sound loader's warning for a sound file whose data size is below 0 (the file's name before it).
    {"shape": r"^%s [a-z]+ [a-z]+ [a-z] [a-z]+ [a-z]+ [a-z]+\.  [A-Z][a-z]+ [a-z]+-[a-z]+ [a-z]+ [a-z]+ [a-z]+ [A-Z]+ "
              r"[a-z]+$", "names": ["his_invalid"]}]

# The makers' developer mode of games 1 to 16: its cheat sheet's pages, which are the program's dialog resources
# (their controls, places and words), and the texts its figures and sheet show, each placed by its shape. `form` names
# the games' forms: "map_screen" and "clicking_clock" (games 1, 2: their own sheets), "title_strings" (games 3 to 5),
# "index_table" (games 6 to 9), "inventory_controls" (games 10 and 11), "raycast_maze" (games 12 to 14),
# "two_characters", "interface_panels". A game lacking a dialog or a text of its engine's set gets a note. Also
# placed: the build line, the scene stack's error, the event names, the Values and Events words, the choices' lines,
# M's and game 16's scene line's words, the titles of 12 to 15.
_DIALOGS = {
    "map_screen": [135, 136, 137, 138, 139, 140, 141, 142, 149, 150, 152],
    "clicking_clock": [135, 136, 137, 138, 139, 140, 141, 142, 149, 150, 152, 153, 154, 155],
    "title_strings": [135, 136, 137, 138, 139, 140, 141, 142, 149, 150, 152, 153, 154, 155, 156, 157, 158, 159, 160, 161],
    "index_table": [135, 136, 152, 160, 161, 187],
    "inventory_controls": [135, 136, 152, 160, 161, 187],
    "raycast_maze": [135, 136, 152, 187, 188],
    "two_characters": [135, 136, 152, 187, 188],
    "interface_panels": [135, 136, 187, 188],
}
_CLOCK = r"^[A-Z](?:%02h?d:){2}%02h?d  [A-Z]%h?d [A-Z]%h?d [A-Za-z]+%-5\.1f"
_SCENE = r"^[A-Z](?:%02h?d:){2}%02h?d  [A-Za-z]+: %3d %3d"
_NO_FILE = r"^[A-Z]+ - [A-Z][a-z]+ [a-z]+'[a-z] [a-z]+ [a-z] [A-Z]+ [A-Z]+ [a-z]+!$"


# (Games 17 and 18's makers' figures: the film line's words, then the run-time line and the texts after it (the
# pointer line, the two light words, the fast mark, the player line, the mark of a film not of the place). Game 18
# adds its sound lines: the ambience and effect channels' name forms and the other channels' names before the line's
# own form.)
_CHEAT_FIGURES = [
    {"shape": r"^ - [A-Z][a-z]+ $", "names": ["film_frame"], "trail": ["film_paused"]},
    {"shape": r"^[A-Z](?:%02hd:){2}%02hd [A-Z][a-z]+%-5\.1f  [A-Z]%1d-%02ld$", "names": ["run"],
     "trail": ["pointer", "day", "night", "fast", "player", "film_away"]},
]
_CHEAT_FIGURES_WITH_SOUNDS = _CHEAT_FIGURES + [
    {"shape": r"^%s - %s %d%%$", "names": ["channel"],
     "lead": ["channel_ambience", "channel_effects", "channel_theme", "channel_music1", "channel_music2",
              "channel_music3", "channel_interface_music", "channel_engine_music", "channel_character_voice",
              "channel_player_voice", "channel_voice1", "channel_voice2", "channel_interface_voice",
              "channel_engine_voice"]},
]


def _developer_texts(form):
    figures = []
    sheet = [{"shape": r"^%d - %s$", "names": ["event_form"], "alike": True}] if form in ("title_strings", "index_table", "inventory_controls") else []
    if form in ("map_screen", "clicking_clock", "title_strings", "index_table", "inventory_controls"):
        # (Games 10 and 11 differ: game 10 has the two lines of 3 to 9, game 11 the one with the timer's index.)
        figures.append({"shape": _CLOCK + r"$", "names": ["clock"]})
        figures.append({"shape": _CLOCK + r"  [A-Z](?:%02h?d:){2}%02h?d$", "names": ["clock_timer"]})
        if form == "inventory_controls":
            figures.append({"shape": _CLOCK + r"  [A-Z]%1d-(?:%02hd:){2}%02hd$", "names": ["clock_index"]})
    if form in ("title_strings", "index_table"):
        # (The raycast maze's Angle line and, just before it, the word it ends with while walls are walked through.)
        figures.append({"shape": r"^[A-Z][a-z]+: %04d/%03d [A-Z][a-z]+: %-5\.1f [A-Z][a-z]+: %2\.1f %s$",
                        "names": ["angle"], "lead": ["ghost"]})
    if form in ("raycast_maze", "two_characters"):
        # (Game 15's text just before is a picture copy's name for the program's log, not a line.)
        figures.append({"shape": _CLOCK + r"  [A-Z]%1d-%02ld$", "names": ["clock_index"]})
    if form == "interface_panels":
        figures.append({"shape": r"^[A-Z](?:%02hd:){2}%02hd [A-Za-z]+%-5\.1f  [A-Z]%1d-%02ld$", "names": ["clock_index"]})
        figures.append({"shape": _SCENE + r"$", "names": ["scene"]})
        figures.append({"shape": r"^[A-Z](?:%02hd:){2}%02hd [A-Za-z]+: %03d %03d  %s$", "names": ["player"],
                        "lead": ["day", "night", "fast"]})
    else:
        figures.append({"shape": _SCENE + r"  [A-Za-z]+: %-10s$", "names": ["scene_film"]})
        if form == "two_characters":
            figures.append({"shape": _SCENE + r" [A-Za-z]+: %-10s$", "names": ["scene_background"]})
            figures.append({"shape": r"^[A-Z](?:%02hd:){2}%02hd::%02d [A-Za-z]+: %3d %3d  %s$", "names": ["player"],
                            "lead": ["day", "night", "fast"]})
        else:
            figures.append({"shape": _SCENE + r" {20}$", "names": ["scene_blank"]})
        if form in ("map_screen", "clicking_clock"):
            figures.append({"shape": r"^[A-Z](?:%02d:){2}%02d  [A-Za-z]+: %3d %3d  %s  %s  %s$", "names": ["player"],
                            "trail": ["end", "fast", "day", "night", "dusk"]})
        elif form != "two_characters":
            figures.append({"shape": r"^[A-Z](?:%02hd:){2}%02hd::%02d [A-Za-z]+: %3d %3d  %s  %s  %s$",
                            "names": ["player"], "lead": ["day", "night", "fast", "end"]})
    # (The error of a cheat file not saved yet; in games 6 to 11 the class name and the inventory cursor's first
    # line ("no item") after it; in game 11 the timers' group caption just before it, in 12 to 16 the timer's and the
    # trigger's.)
    if form in ("index_table", "inventory_controls"):
        sheet.append({"shape": _NO_FILE, "names": ["no_file"], "trail": [None, "none"]})
        if form == "inventory_controls":
            sheet.append({"shape": _NO_FILE, "names": [None], "gap": 0,
                          "near_before": [["timer_caption", r"^[A-Z][a-z]+ [A-Z][a-z]+ %d$"]]})
    elif form in ("raycast_maze", "two_characters", "interface_panels"):
        sheet.append({"shape": _NO_FILE, "names": ["no_file"], "lead": ["timer_caption", "trigger_caption"]})
    else:
        sheet.append({"shape": _NO_FILE, "names": ["no_file"], "alike": True})
    # (The sheets' titles: games 1 to 3 a General sheet and Events sheets (numbered in 2 and 3), the others one; in
    # games 12 to 15 the title runs on from the data before it and is not placed. Games 3 to 5's rules fit game 3's
    # titles or games 4's and 5's, each in its own program.)
    if form in ("map_screen", "clicking_clock", "title_strings"):
        sheet.append({"shape": r"^[A-Z][a-z]+ [A-Z][a-z]+ (?:: )?(?:[A-Za-z]+ )+- (?:[A-Z][a-z]+ ){2}[A-Z][a-z]+$",
                      "names": ["title", "title_events"] if form == "map_screen" else ["title"]})
        if form != "map_screen":
            sheet.append({"shape": r"^[A-Z][a-z]+ [A-Z][a-z]+ (?:: )?(?:[A-Za-z]+ )+- (?:[A-Z][a-z]+ ){3}\d$",
                          "names": ["title_events1", "title_events2"] + (["title_events3"] if form == "title_strings" else [])})
    # (In games 12 to 15 the title is preceded by the last two bytes of a number the scan reads as letters: the title
    # is placed from its third character, where the sheet's code points.)
    title = r"[A-Z][a-z]+ [A-Z][a-z]+(?: [A-Z][a-z]+)? :(?: [A-Za-z]+)*(?: -)? [A-Z][a-z]+ [A-Z][a-z]+$"
    if form in ("raycast_maze", "two_characters"):
        sheet.append({"shape": r"^[\x21-\x7e]{2}" + title, "names": ["title"], "cut": 2})
    elif form not in ("map_screen", "clicking_clock"):
        sheet.append({"shape": r"^" + title, "names": ["title"]})
    # (The Values page's mark of a value never set, kept in many copies.)
    if form in ("index_table", "inventory_controls", "raycast_maze", "two_characters", "interface_panels"):
        sheet.append({"shape": r"^-{3}$", "names": ["no_value"], "alike": True})
    # (Games 12 to 16: the Values page's list lines (a form with the line's number) and
    # the last line of the first list, in 16 with another text between; the Events page's generated names (the
    # awards and the timers, the class lists' names), in 15 and 16 only the timers and one class.)
    if form in ("raycast_maze", "two_characters"):
        sheet.append({"shape": r"^[A-Z][a-z]+_%d$", "names": ["resource_line"],
                      "lead": ["second_chance", "table_line", "combo_line"]})
    elif form == "interface_panels":
        sheet.append({"shape": r"^[A-Z][a-z]+_%d$", "names": ["resource_line"],
                      "lead": ["second_chance", "current_day", "table_line"]})
    if form == "raycast_maze":
        sheet.append({"shape": r"^[A-Z][a-z]{3}_[A-Z][a-z]{6}$", "names": ["said_comment"],
                      "lead": ["meta_award", "timer", "generic", "empty"], "trail": [None, None, "false", "true"]})
    elif form in ("two_characters", "interface_panels"):
        sheet.append({"shape": r"^[A-Z][a-z]{4}$", "then": [r"^[A-Z][a-z]{6}$", r"^[A-Z][a-z]{4}$", r"^[A-Z][a-z]{3}$"],
                      "names": ["timer"], "trail": ["generic", "false", "true"]})
    dialogs = {"dialogs": _DIALOGS[form]}
    if form in ("raycast_maze", "two_characters", "interface_panels"):
        dialogs["inits"] = [188]  # (the Events page's choices' lines)
    out = {"cheat-dialogs": [dialogs], "figures": figures, "cheat-sheet": sheet}
    # (Ctrl+V's build line: its form, the form of the program file's date, the version
    # resource's FileVersion string and the three kind words, by the pointer table the fourth version number indexes;
    # game 1 has no kind, game 16 no build line.)
    if form != "interface_panels":
        out["build-line"] = [{"shape": r"^[A-Z][a-z]+ %s, v%d\.%1d%1d(?: %s)?$", "names": ["form"]},
                             {"shape": r"^%u-%u-%u %u:%02u:%02u$", "names": ["date_form"]},
                             {"version": "FileVersion", "names": ["version"]}]
        if form != "map_screen":
            out["build-line"].append({"pointers": r"^[A-Z][a-z]{3,4}$", "count": 3, "names": ["demo", "beta", "final"]})
        # (The scene stack's error when a pop finds nothing pushed.)
        out["scene-stack"] = [{"shape": r"^[A-Z]+ - (?:[a-z]+ ){10}[a-z]+!!$", "names": ["pop_error"], "alike": True},
                              # (Its box's caption: the application's title, the string table's entry 0xE000, as the
                              # framework's message box takes it.)
                              {"string_table": 0xE000, "names": ["caption"]}]
    # (Games 6 to 11's event names: the program's table of pointers, one name per flag.)
    if form in ("index_table", "inventory_controls"):
        out["event-names"] = [{"pointers": r"^[A-Z]{2}_[\x21-\x7e]+ *$", "least": 100, "numbered_names": ""}]
    # (M's film lines in games 15 and 16 and game 16's scene line.)
    if form in ("two_characters", "interface_panels"):
        figures.append({"shape": r"^ - [A-Z][a-z]+ $", "names": ["film_frame"], "trail": ["film_paused"]})
        figures.append({"shape": r"^ - [A-Z][a-z]+ [a-z]+ [a-z]+!$", "names": ["film_away"]})
    if form == "interface_panels":
        figures.append({"shape": r"^%d:%d - $", "names": ["scene_numbers"], "lead": ["scene_word"]})
        figures.append({"shape": r"^[A-Z][a-z] [A-Z][a-z]+ [A-Z][a-z]+$", "names": ["no_scene"]})
        out["quick-save"] = [{"shape": r"^#\$[A-Z][a-z][A-Z][a-z]{2}[A-Z][a-z]{3}[A-Z][a-z]{4}[A-Z][a-z]{3}&#$",
                              "names": ["name"], "trail": ["save_failed", "load_failed"]}]
        out["cheat-sheet"].append({"shape": r"^_[A-Z]{2}[A-Z][a-z]{4}[A-Z][a-z]{3}$", "names": ["cheat_game"]})
    return out


# ---------------------------------------------------------------- the forms

# One entry per form of the originals' data. "signature" is checked against facts
# read from the game's data; every key must match. A form whose games' programs differ in some record types has
# "variants": each one's "when" is checked against the same facts (a boot summary size, boot chunks it has or lacks, a
# boot chunk's size), and the records of every variant that matches replace or add to the form's own. Where a
# form has a "puzzle_catalog", its puzzles are those of the catalog that its records name.
ENGINES = [
    {
        # (Game 1: see docs/engine-families.md. The archive is CIF TREE WayneSikes 2.0, the only
        # one of its kind. The original names every type below; its records are in the units of
        # _SMALL_UNITS. The conversation is type 50 (a film, a caption, the replies); 60 to 68 are its map's records.)
        "form": "map_screen",
        "signature": {
            "archive": "CIF TREE WayneSikes",
            "archive_minor": 0,
            "boot_summary_size": 520,
            "boot_has": (),
            "boot_lacks": (),
        },
        "records": {
            **_SHARED_RECORD_TYPES,
            50: "conversation:video/map-screen",
            51: "secondary-video/index-table",
            53: "movie/index-table",
            54: "bitmap-animation/map-screen",
            55: "bitmap-animation:interruptible/map-screen",
            60: "map-call/map-screen",
            61: "map-call:1fr/map-screen",
            62: "map-call:frames/map-screen",
            63: "map-location-access/map-screen",
            66: "map-sound/map-screen",
            67: "map-video-override/map-screen",
            68: "map-video-override:off/map-screen",
            108: "ordering/map-screen",
            114: "rotating-lock/map-screen",
            115: "lever",
            116: "telephone/map-screen",
            117: "slider",
            118: "password/map-screen",
            120: "add-item:short",
            122: "show-item/map-screen",
            150: "play-sound/map-screen",
            151: "play-sound/map-screen",
            153: "play-sound:hotspots/map-screen",
            160: "hint-system/map-screen",
        },
        "record_units": _SMALL_UNITS,
        # (Games 1 and 2's hover: 14 and the map calls 61 and 62 show the exit, every other type the
        # hotspot; no directions.)
        "record_pointers": {"10": "hotspot", "11": "hotspot", "14": "exit", "61": "exit", "62": "exit"},
        "puzzle_catalog": _PUZZLES_SMALL_UNITS,
        # (The telephone's "ringing" caption as games 3 to 5's. The hint system's tables (Ned's, Bess's and George's, 11
        # entries of 648 bytes each, numbered 0 to 32 in a row): placed by that numbering. The text box's errors: its
        # conversation writer's four as game V01's and its other records' writer's three.)
        "program_texts_by_place": {"telephone": [_TELEPHONE_CAPTIONS],
                                   "hints": [{"numbered": [648, 33], "names": ["tables"]}],
                                   "text-box": _TEXT_BOX_ERRORS + _PLAIN_TEXT_BOX_ERRORS,
                                   "sound": _SOUND_OPEN_ERROR,
                                   **_developer_texts("map_screen")},
        "controls": {"keyboard": True, "arrows": False},
        # (Games 1 and 2: the sound object's own three lists; channels 9 to 16 in none.)
        "sound_channels": {
            "voice": [7, 8, 30],
            "music": [0, 1, 2, 19, 27, 28, 29],
            "effects": [3, 4, 5, 6, 17, 18, 20, 21, 22, 23, 24, 25, 26, 31],
        },
        # (A pointer set holds 4 kinds in game 1 and 5 in game 2: no move shapes.)
        "pointers": {
            "move": {},
            "classes": _classes_set_looks(4),
        },
    },
    {
        # (V01, the earliest form of the engine (DD-004, DD-047). It is of game 1's family, beside game 1's: the same
        # record framing and units, but no main archive: its chunk files are loose in an iff folder (the boot file
        # iff/BOOT.IFF, tagged FORM), its pictures and fonts loose BMP files. Its boot summary is 509 bytes and its boot
        # has a clock chunk (CLOK) that game 1's lacks; no difficulty (no 113, no HINT) and no hint system. The original
        # names every type below. 20 and 21 set a palette of the scene's list; 40 to 47 and 64, 65 are its light
        # effects; 13 is a scene change with hotspots, each with its own scene; 50 to 53, 108, 150, 151 and 153 are its
        # own forms of game 1's types; 152 is a sound panned to a frame.)
        "form": "loose_files",
        "signature": {
            "archive": "loose chunk files",
            "archive_minor": 0,
            "boot_summary_size": 509,
            "boot_has": ("CLOK",),
            "boot_lacks": ("HINT",),
        },
        "records": {
            **{k: v for k, v in _SHARED_RECORD_TYPES.items() if k != 113},
            13: "scene-change:frames-scenes",
            20: "palette:this-scene",
            21: "palette:next-scene",
            40: "lightning",
            41: "lightning:off",
            42: "ambient-light:up",
            43: "ambient-light:down",
            44: "ambient-light:time-of-day",
            45: "ambient-light:time-of-day-off",
            46: "flicker",
            47: "flicker:off",
            50: "conversation:video/loose-files",
            51: "secondary-video/loose-files",
            52: "secondary-video/loose-files",
            53: "movie/loose-files",
            60: "map-call/map-screen",
            61: "map-call:1fr/map-screen",
            62: "map-call:frames/map-screen",
            63: "map-location-access/map-screen",
            64: "map-lightning",
            65: "map-lightning:off",
            66: "map-sound/map-screen",
            67: "map-video-override/map-screen",
            68: "map-video-override:off/map-screen",
            108: "ordering/loose-files",
            120: "add-item:short",
            122: "show-item/map-screen",
            150: "play-sound/loose-files",
            151: "play-sound:stream/loose-files",
            152: "play-sound:pan-anchor",
            153: "play-sound:hotspots/loose-files",
        },
        "record_units": _SMALL_UNITS,
        # (As game 1's hover shows them.)
        "record_pointers": {"10": "hotspot", "11": "hotspot", "13": "hotspot", "14": "exit", "61": "exit", "62": "exit"},
        "controls": {"keyboard": True, "arrows": False},
        "pointers": {
            "move": {},
            "classes": _classes_set_looks(4),
        },
        # (The sound object's own three lists, games 1's and 2's (the master volumes act on
        # the channels of their class); every channel up to 15 is first given no class, so 9 to 16 are in none.)
        "sound_channels": {
            "voice": [7, 8, 30],
            "music": [0, 1, 2, 19, 27, 28, 29],
            "effects": [3, 4, 5, 6, 17, 18, 20, 21, 22, 23, 24, 25, 26, 31],
        },
        # (From its game program: the makers' figures (D), game 1's three lines in their own forms, the
        # clock's rate one place narrower, the light words its time of day's three (in the order end, fast, dusk,
        # night, day); the cheat sheet (C): its eight pages' dialogs, its title (the text before the sheet's closing
        # log line) and the error of a cheat file not saved yet; Ctrl+V's last line, its own form; with DebugOutput, the
        # condition box's two forms (inventory, event flag) and its caption, the application title the framework's box
        # takes.)
        "program_texts_by_place": {
            "figures": [
                {"shape": r"^[A-Z](?:%02h?d:){2}%02h?d  [A-Z]%h?d [A-Z]%h?d [A-Za-z]+%-4\.1f$", "names": ["clock"]},
                {"shape": r"^[A-Z](?:%02h?d:){2}%02h?d  [A-Z]%h?d [A-Z]%h?d [A-Za-z]+%-4\.1f  [A-Z](?:%02h?d:){2}%02h?d$",
                 "names": ["clock_timer"]},
                {"shape": _SCENE + r"  [A-Za-z]+: %-10s$", "names": ["scene_film"]},
                {"shape": _SCENE + r" {20}$", "names": ["scene_blank"]},
                {"shape": r"^[A-Z](?:%02d:){2}%02d  [A-Za-z]+: %3d %3d  %s  %s  %s$", "names": ["player"],
                 "trail": ["end", "fast", "dusk", "night", "day"]},
            ],
            "cheat-dialogs": [{"dialogs": [136, 135, 137, 139, 140, 141, 142, 138]}],
            "cheat-sheet": [
                {"shape": _NO_FILE, "names": ["no_file"]},
                {"shape": r"^[A-Z][a-z]+[A-Z][a-z]+\(\) - p[A-Z][a-z]+\d->[A-Z][a-z]+ [A-Z][a-z]+$", "names": [None],
                 "lead": ["title"]},
            ],
            "build-line": [{"shape": r"^v%d\.%1d%1d$", "names": ["form"]}],
            "conditions": [
                {"shape": r'^[A-Z]+ - [A-Z][a-z]+ [a-z]+ [a-z]+ [a-z]+ [A-Z]+ %d, "%s", [a-z]+ [a-z]+$',
                 "names": ["inventory_state"]},
                {"shape": r'^[A-Z]+ - [A-Z][a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [A-Z]+ %d, "%s", [a-z]+ [a-z]+$',
                 "names": ["flag_state"]},
                {"string_table": 0xE000, "names": ["caption"]},
            ],
            # (From its game program: the error its measuring and its drawing of a line end the program
            # with on a mark outside its fonts' classes; the text box writer's four (the caption's begin mark missing,
            # its end mark missing, the page overrun at the end and on a new line). Each shown in the framework's box,
            # captioned as the condition box is, whatever DebugOutput says. The other records' writer serves type 75
            # alone, and no record of that type is in the data: its errors are not placed.)
            "fonts": [{"shape": r"^[A-Z]+ - [A-Z][a-z]+ [A-Z]+ [a-z]+: %c$", "names": ["unsupported"]}],
            "text-box": _TEXT_BOX_ERRORS,
        },
        # (Its launcher, the program the player starts first: a dialog of its own (its choices: play
        # the game, play the opening clip, leave) and the message box it ends with when the clip will not play. The
        # program is packaged whole beside the game's and its words placed: the dialog resource whole, the message by
        # its shape (the clip's source error, the window's and the play's after it; before it the clip's name, the one
        # the clip is opened by from the first disc's video folder). The launcher is the installation's
        # program, other than the game's, in which every rule places its text (its name is not written here, DD-004).)
        "launcher": {
            "program_texts_by_place": {
                "launcher": [{"dialogs": [102]},
                             {"shape": r"^[A-Z]+ - [A-Z][a-z]+[A-Z][a-z]+\(\) - [a-z]+ [A-Z][a-z]+[A-Z][a-z]+[A-Z][a-z]+$",
                              "names": ["source_error"], "lead": [None, "clip"], "trail": [None, "play_error"]}],
            },
        },
    },
    {
        # (Game 2: game 1's record set and units with the conversation, overlay and inventory
        # objects of games 3 to 5 and the puzzles 200 to 205; the first game known on it is game 2.
        # Its archive is CIF TREE WayneSikes 2.1 with 70-byte entries, its boot summary 578 bytes. The full
        # conversation (56 with a film, 57 with cels, 58 with neither) is games 3 to 5's with these units, two-byte
        # counts and two bytes after each scene change.)
        "form": "clicking_clock",
        "signature": {
            "archive": "CIF TREE WayneSikes",
            "archive_minor": 1,
            "boot_summary_size": 578,
            "boot_has": ("FONT",),
            "boot_lacks": ("TASK",),
        },
        "records": {
            **_SHARED_RECORD_TYPES,
            40: "special-effect:short",
            51: "secondary-video/index-table",
            53: "movie/index-table",
            54: "overlay/clicking-clock",
            56: "conversation:full-video/clicking-clock",
            57: "conversation:full-cels",
            58: "conversation:full",
            # (Game 2's layout: a signed size word, then that many bytes of text, then the conditions.)
            75: "text-box/clicking-clock",
            108: "ordering/map-screen",
            114: "rotating-lock/map-screen",
            115: "lever",
            116: "telephone/map-screen",
            117: "slider",
            118: "password/map-screen",
            120: "add-item:short",
            # (Game 2: game 1's 60-byte show-item, the click on channel 24.)
            122: "show-item/map-screen",
            # (Game 2: game 1's 43-byte sound and hotspot sound, run as game 1's; 151 and 153 have
            # no records in game 2's data.)
            150: "play-sound/map-screen",
            151: "play-sound/map-screen",
            153: "play-sound:hotspots/map-screen",
            # (Game 2 runs 160 as game 1's, but never fills the characters' routine table, and no 160 record
            # exists in its data: left unclassed.)
            160: "hint-system",
            200: "sound-equalizer",
            201: "tower",
            202: "bomb",
            203: "ripped-letter/title-strings",
            204: "override-lock",
            205: "riddle",
        },
        "record_units": _SMALL_UNITS,
        "record_pointers": {"10": "hotspot", "11": "hotspot", "14": "exit", "61": "exit", "62": "exit"},
        "puzzle_catalog": _PUZZLES_SMALL_UNITS,
        # (The telephone's "ringing" caption as games 3 to 5's. The text box's errors: its conversation writer's four
        # under its own writer's name and its other records' writer's three.)
        "program_texts_by_place": {"telephone": [_TELEPHONE_CAPTIONS],
                                   "text-box": _TEXT_BOX_ERRORS + _PLAIN_TEXT_BOX_ERRORS,
                                   "sound": _SOUND_OPEN_ERROR, "load-save": _EMPTY_SLOT_CAPS,
                                   **_developer_texts("clicking_clock")},
        # (As game 1's, assumed for game 2.)
        "controls": {"keyboard": True, "arrows": False},
        # (Game 2: game 1's lists.)
        "sound_channels": {
            "voice": [7, 8, 30],
            "music": [0, 1, 2, 19, 27, 28, 29],
            "effects": [3, 4, 5, 6, 17, 18, 20, 21, 22, 23, 24, 25, 26, 31],
        },
        "pointers": {
            "move": {},
            "classes": _classes_set_looks(5),
        },
    },
    {
        # (Games 3 to 5: see docs/engine-families.md. Archive CIF TREE WayneSikes 2.1 with
        # early-order entries, boot summary 404 bytes in all three. They share games 6 to 9's numbering with fewer
        # types; the games differ only by adding types, but for game 3's password (281 bytes) and safe dial (979), and
        # game 5's ripped letter (1209): the variants below, told apart by game 3's boot lacking the PLGO chunk and
        # game 5's clock chunk being 1038 bytes. Game 3's 13 (7 records) is game 8's conditional change, 52 bytes and
        # its hotspots. 24 (the change by the item in hand) is in games 4 and 5 (game 3 has none, and its data no
        # record); 123 (an item's remark) and 76 (the text box cleared) are in all three.)
        "form": "title_strings",
        "signature": {
            "archive": "CIF TREE WayneSikes",
            "archive_minor": 1,
            # (nd03=nd04=nd05=404; uniquely below nd06-09's 474-496 and above nd10-11's 398-402.)
            "boot_summary_size": 404,
            "boot_has": ("FONT",),
            "boot_lacks": ("TASK",),
        },
        "records": {
            **_SHARED_RECORD_TYPES,
            13: "scene-change:condition",
            15: "scene-change:1fr", 16: "scene-change:1fr", 17: "scene-change:1fr", 18: "scene-change:1fr",
            22: "scene-change:1fr", 23: "scene-change:1fr",
            19: "scene-change:frames", 20: "scene-change:frames", 21: "scene-change:frames",
            24: "scene-change:by-item",
            40: "special-effect:short",
            51: "secondary-video/index-table", 52: "secondary-video/index-table",
            53: "movie/index-table",
            54: "overlay",
            # (The full conversation with the line on channel 12, the reply on 13 and the flag list's item rule, as
            # games 3, 4 and 5 run it (`/title-strings`); show-item as game 6's, in games 3 and 4.)
            57: "conversation:full-cels/title-strings",
            58: "conversation:full/title-strings",
            75: "text-box",
            76: "text-box:clear",
            99: "event-flags:hotspot-cursor",
            108: "ordering/title-strings",
            114: "rotating-lock/title-strings",
            116: "telephone/title-strings",
            117: "slider",
            118: "password:answer-lists/title-strings",
            120: "add-item:short",
            122: "show-item/index-table",
            123: "item-remark",
            150: "play-sound:full/title-strings",
            151: "play-sound:full/title-strings",
            # (AT_PLAY_SOUND_FRAME_ANCHOR in the record loader's log: a sound anchored to a frame of the view, in
            # game 3; no game's data has one.)
            152: "play-sound:frame-anchor/title-strings",
            154: "stop-sound", 155: "stop-sound",
            157: "play-sound:full-caption/title-strings",
            170: "set-clock/title-strings",
            203: "ripped-letter/title-strings",
            204: "override-lock",
            206: "raycast",
            207: "tangram",
            208: "ordering:piano/title-strings",
            209: "turning",
            210: "safe-dial/title-strings",
            211: "collision/title-strings",
            212: "ordering:order-items",
            213: "collision:tile-move/title-strings",
            214: "ordering:keypad/title-strings",
            215: "maze-chase/title-strings",
        },
        "variants": [
            {"when": {"boot_lacks": ("PLGO",)},
             "records": {118: "password/title-strings", 210: "safe-dial:ten-positions/title-strings"}},
            {"when": {"boot_chunk_sizes": {"CLOK": 1038}},
             "records": {203: "ripped-letter:grid-bytes/title-strings"}},
        ],
        "record_pointers": _HOTSPOT_TYPE_POINTERS,
        "puzzle_catalog": _PUZZLES_FULL_UNITS,
        # Text the telephone shows that the program keeps (the caption while the call rings, with the text box's
        # marks), found by place as for "arx_scripts" (see there): the one text of its shape.
        # (The condition loader's message, as games 10 to 15's; the string table has its caption.)
        # (Games 3 to 5: the error their two line drawings and their measuring end the
        # program with on a mark outside the fonts' classes, in the framework's box as game V01's (see there), each
        # naming the character and the text: three texts, in this order.)
        "program_texts_by_place": {"telephone": [_TELEPHONE_CAPTIONS], "conditions": _CONDITION_ERROR_WITH_ORDER,
                                   "sound": _SOUND_LOAD_ERROR + _FRAME_ANCHOR_ERROR, "load-save": _EMPTY_SLOT_CAPS_ENDING,
                                   "fonts": [{"shape": r"^[A-Z]+ - [A-Za-z]+\(\) - [A-Z][a-z]+ [A-Z]+ [a-z]+ %c [a-z]+ [a-z]+ %s$",
                                              "names": ["unsupported_draw", "unsupported_draw_dx", "unsupported_width"]}],
                                   **_developer_texts("title_strings")},
        "controls": {"keyboard": True, "arrows": False},
        # (Games 3 to 5: channel 3 is music; 14, 15, 16 and 28 in no list.)
        "sound_channels": {
            "voice": [12, 13, 30],
            "music": [0, 1, 2, 3, 19, 26, 27, 29],
            "effects": [4, 5, 6, 7, 8, 9, 10, 11, 17, 18, 20, 21, 22, 23, 24, 25, 31],
        },
        # (Games 3 and 4: the hover's pointer by record type, 3 the turn back over a scene change
        # of the exit kind and the moves 6 to 11 (types 8 to 11 from game 4 on); the edges show 6 and 7.)
        "pointers": {
            "move": {"3": "around", "6": "left", "7": "right", "8": "forward", "9": "back",
                     "10": "up", "11": "down"},
            "classes": _classes_types(12),
        },
    },
    {
        # (Games 6 to 9: see docs/engine-families.md. The four games share most types and
        # differ in some (108, 151, 157, 158, 61 and 67 to 70, 140 and 149, the later puzzles): the records below are
        # what all four have, and each game's own are a variant told by its boot summary's size (474, 480, 476, 496).
        # Their records are in the later units (33-byte names, 20-byte scene changes, 16-byte conditions). 24 (the
        # change by the item in hand), 123 (an item's remark), 76 (the text box cleared: the type is here, no game
        # has a record), and in their variants 124 (an item's enabling, games 7 to 9) and 126 (an item's view, games 8
        # and 9, as game 10's).)
        "form": "index_table",
        "signature": {
            "archive": "CIF TREE WayneSikes",
            "archive_minor": 1,
            # (nd06=474, nd07=480, nd08=476, nd09=496; all have FONT in boot, none have TASK.)
            "boot_summary_size": (474, 476, 480, 496),
            "boot_has": ("FONT",),
            "boot_lacks": ("TASK",),
        },
        "records": {
            **_SHARED_RECORD_TYPES,
            13: "scene-change:condition",
            15: "scene-change:1fr", 16: "scene-change:1fr", 17: "scene-change:1fr", 18: "scene-change:1fr",
            22: "scene-change:1fr", 23: "scene-change:1fr",
            19: "scene-change:frames", 20: "scene-change:frames", 21: "scene-change:frames",
            24: "scene-change:by-item",
            40: "special-effect",
            51: "secondary-video/index-table", 52: "secondary-video/index-table",
            53: "movie:end-kind/index-table",
            54: "overlay",
            # (The full conversation with the line on channel 12, the reply on 13 and the flag list's item rule, as
            # game 7 runs it (`/title-strings`); games 6, 8 and 9 take their own below.)
            57: "conversation:full-cels/title-strings",
            58: "conversation:full/title-strings",
            59: "conversation:full-cels-keyed/title-strings",
            60: "conversation:full-keyed/title-strings",
            75: "text-box",
            76: "text-box:clear",
            99: "event-flags:hotspot-cursor",
            108: "main-menu",
            114: "rotating-lock/title-strings",
            116: "telephone/title-strings",
            117: "slider",
            118: "password",
            120: "add-item",
            122: "show-item",
            123: "item-remark",
            150: "play-sound:full",
            # (The frame-anchored sound, as games 3 to 5's: games 6 to 9 load and run it alike; no game's
            # data has one.)
            152: "play-sound:frame-anchor/title-strings",
            157: "play-sound:full-caption",
            158: "play-sound:full-random",
            170: "set-clock/title-strings",
            203: "ripped-letter:grid-bytes/title-strings",
            207: "tangram",
            208: "ordering:piano/title-strings",
            209: "turning",
            210: "safe-dial/title-strings",
            211: "collision/title-strings",
            212: "ordering:order-items",
            213: "collision:tile-move/title-strings",
            214: "ordering:keypad/index-table",
            215: "maze-chase/title-strings",
            216: "peephole",
            217: "pointer-light",
            218: "bul/index-table",
            219: "bball",
            220: "two-dial/index-table",
            221: "bul/index-table",
            222: "assembly",
            223: "cube",
        },
        "variants": [
            # (Game 6: no terse records; the full sound is also 151; the ordering puzzle is 108; the autotext panel is
            # 61 and 65 to 67 work on the boot's puzzle table (TABL); the effect has no rectangle; 221 is the ham radio.
            # Its full conversations take its own run rules (`/index-table`), and its show-item (122) is its own; its
            # autotext panel writes into the game-wide surfaces (`text-panel:autotext/index-table`).)
            {"when": {"boot_summary_size": 474},
             "records": {57: "conversation:full-cels/index-table", 58: "conversation:full/index-table", 59: "conversation:full-cels-keyed/index-table",
                         60: "conversation:full-keyed/index-table", 122: "show-item/index-table",
                         40: "special-effect:short", 53: "movie/index-table", 61: "text-panel:autotext/index-table", 65: "table-index:overlay",
                         66: "table-index:sound", 67: "table-index:set-value", 108: "ordering/title-strings",
                         151: "play-sound:full", 153: "play-sound:full-hotspots", 206: "raycast",
                         214: "ordering:keypad/title-strings", 221: "ham-radio"}},
            # (Games 7 to 9 alike.)
            {"when": {"boot_summary_size": (476, 480, 496)},
             "records": {25: "scene-change:hotspot-same-view", 55: "overlay:static-short", 56: "overlay:animated-short",
                         97: "event-flags:short", 98: "event-flags:short-hotspot-cursor", 119: "ordering/title-strings",
                         124: "item-enable", 125: "pop-scene", 151: "play-sound:random", 159: "play-sound", 224: "ordering:grid-keypad/index-table"}},
            # (Game 7.)
            {"when": {"boot_summary_size": 480},
             "records": {61: "text-panel:autotext-journal/index-table", 65: "table-index:overlay", 66: "table-index:sound",
                         67: "table-index:set-value", 124: "item-enable/index-table", 140: "set-volume", 203: "ripped-letter/index-table",
                         225: "spigot"}},
            # (Games 8 and 9: the terse conversation without the frame word, the notebook's lists, values and the
            # puzzles they add; the full sound sets its flag as it starts (`play-sound:full/index-table`).)
            {"when": {"boot_summary_size": (476, 496)},
             "records": {150: "play-sound:full/index-table", 157: "play-sound:full-caption/index-table", 158: "play-sound:full-random/index-table",
                         26: "interactive-video", 62: "conversation:cels/index-table", 63: "conversation/index-table",
                         67: "text-panel/index-table", 68: "text-panel:scroll/index-table", 70: "text-panel:list-scroll",
                         77: "set-value", 78: "set-value:combined", 79: "value-test", 126: "view-item/inventory-controls", 161: "play-sound:flag", 208: "ordering:piano/index-table", 213: "collision:tile-move/index-table",
                         225: "spigot", 226: "cutting", 228: "match", 229: "arcade", 230: "telephone:send-key/index-table",
                         232: "angle-toss"}},
            # (Game 8: its full conversations take game 6's run rules (`/index-table`).)
            {"when": {"boot_summary_size": 476},
             "records": {57: "conversation:full-cels/index-table", 58: "conversation:full/index-table", 59: "conversation:full-cels-keyed/index-table",
                         60: "conversation:full-keyed/index-table",
                         71: "list-entry:add/index-table", 72: "list-entry:delete/index-table", 73: "list-entry:mark/index-table",
                         124: "item-enable:words-first/index-table", 140: "set-volume", 203: "ripped-letter:word-arrays/index-table", 231: "quiz:fixed-boxes/index-table"}},
            # (Game 9: its list entries take a flag when the mark is 10 or more; its two dials set their solved flag and
            # are never solved toward scene 9999. Its full conversations run by game 8's
            # executor (`/index-table`).)
            {"when": {"boot_summary_size": 496},
             "records": {57: "conversation:full-cels/index-table", 58: "conversation:full/index-table", 59: "conversation:full-cels-keyed/index-table",
                         60: "conversation:full-keyed/index-table",
                         71: "list-entry:add:flag-after-mark/index-table", 72: "list-entry:delete/index-table", 73: "list-entry:mark/index-table",
                         117: "slider/index-table", 148: "screen-file", 149: "set-volume", 203: "ripped-letter", 231: "quiz/index-table",
                         220: "two-dial:solved-flag/index-table",
                         233: "sound-match", 234: "one-build/index-table", 235: "multi-build/index-table", 237: "whale-survivor",
                         238: "memory/index-table"}},
        ],
        "record_pointers": _HOTSPOT_TYPE_POINTERS,
        "puzzle_catalog": _PUZZLES_FULL_UNITS,
        # (The telephone's caption as games 3 to 5's; games 8 and 9 also hold the cell phone's caption while it dials,
        # the second text of the shape.)
        # (The picture names by which an overlay or the peephole shows an autotext surface: three plain ones and, in
        # games 6 and 7, the journal's; each kept in several copies; games 8 and 9 have no journal name.)
        "program_texts_by_place": {"telephone": [dict(_TELEPHONE_CAPTIONS, names=["ringing", "dialing"], up_to=True)],
                                   "conditions": _CONDITION_ERROR_WITH_ORDER,  # (as games 3 to 5's: see there)
                                   "sound": _SOUND_LOAD_ERROR + _FRAME_ANCHOR_ERROR,  # (as games 3 to 5's)
                                   "load-save": [dict(_EMPTY_SLOT_CAPS_ENDING[0], may_lack=True)],  # (game 6's alone)
                                   "autotext": [{"shape": r"^[A-Z]{3}_[A-Z]{8}1$", "names": ["text1"], "alike": True},
                                                {"shape": r"^[A-Z]{3}_[A-Z]{8}2$", "names": ["text2"], "alike": True},
                                                {"shape": r"^[A-Z]{3}_[A-Z]{8}3$", "names": ["text3"], "alike": True},
                                                {"shape": r"^[A-Z]{3}_[A-Z]{11}$", "names": ["journal"], "alike": True},
                                                # (Games 8 and 9's list page name, with which their scroll panels name
                                                # the surface their peephole shows: the one such text kept in a row of
                                                # its own copies; games 6 and 7 have none.)
                                                {"shape": r"^[A-Z]{3}_[A-Z]{8}$", "then": [r"^[A-Z]{3}_[A-Z]{8}$"],
                                                 "names": ["listpage"], "alike": True}],
                                   # (The ham radio's Morse entry, game 6's: its words open with a
                                   # font code and close with the end code that follows it; the next is the code cut
                                   # from the record's dot and dash words.)
                                   "ham_radio": [{"shape": r"^<f[0-9]>$", "names": ["morse_start"],
                                                  "trail": ["morse_end", "morse_cut"]}],
                                   # (Games 8 and 9's list page (70): a marked entry is
                                   # preceded by its mark between the two texts that lie before the page's error text;
                                   # games 6 and 7 have neither (their error names the journal).)
                                   "list_page": [{"shape": r"^[A-Z]{8} [a-z]{5} - [a-z]{3} [a-z]{4} [a-z]{4} [a-z]{7} [a-z]{2} [a-z]{4}$",
                                                  "names": ["too_many"],
                                                  "near_before": [["mark_open", r"^<$"], ["mark_close", r"^>$"]],
                                                  "gap": 2}],
                                   **_developer_texts("index_table")},
        "controls": {"keyboard": True, "arrows": False},
        # (Games 6 to 9: channel 3 is music; 14, 15, 16 and 28 in no list.)
        "sound_channels": {
            "voice": [12, 13, 30],
            "music": [0, 1, 2, 3, 19, 26, 27, 29],
            "effects": [4, 5, 6, 7, 8, 9, 10, 11, 17, 18, 20, 21, 22, 23, 24, 25, 31],
        },
        # (Games 6 and 9: the edge pointers are 12 at the left and 13 at the right, 15 and 14
        # in a scene marked 77.)
        "pointers": {
            "move": {"3": "around", "6": "left", "7": "right", "8": "forward", "9": "back", "10": "up",
                     "11": "down", "12": "turn-left", "13": "turn-right", "15": "turn-left", "14": "turn-right"},
            "classes": _classes_types(20),
        },
    },
    {
        "form": "inventory_controls",
        "signature": {
            "archive": "CIF TREE WayneSikes",
            "archive_minor": 1,
            # (nd10's summary is 398 bytes: it lacks nd11's late-night hour and flag, and is otherwise laid out the
            # same; its records are this form's, but for its own puzzles.)
            "boot_summary_size": (398, 402),
            "boot_has": ("TASK", "UIIV"),
            "boot_lacks": ("EVNT",),
        },
        "records": {
            10: "scene-change",
            11: "scene-change:hotspot",
            12: "scene-change:frames-short",
            # (13 to 20, in game 10 and the same in game 11: one-frame changes, games 6 to 9's
            # layout and rule (a scene change, the frame, the place); each type's pointer is in "record_pointers".)
            13: "scene-change:1fr", 14: "scene-change:1fr", 15: "scene-change:1fr", 16: "scene-change:1fr",
            17: "scene-change:1fr", 18: "scene-change:1fr", 19: "scene-change:1fr", 20: "scene-change:1fr",
            21: "scene-change:hotspot-same-view",
            22: "scene-change:frames", 23: "scene-change:frames", 24: "scene-change:frames", 25: "scene-change:frames",
            27: "scene-change:by-item",
            28: "interactive-video",
            29: "control-interface",
            32: "popup-prep",
            40: "special-effect",
            45: "movie:random",
            46: "movie-random-control",
            51: "secondary-video",
            53: "movie",
            54: "overlay",
            55: "overlay:static-short",
            56: "overlay:animated-short",
            62: "conversation:cels",
            63: "conversation",
            67: "text-panel",
            68: "text-panel:scroll",
            69: "timer-control",
            71: "list-entry:add", 72: "list-entry:delete", 73: "list-entry:mark",
            # (74, game 10's: 75's layout, but its own working: the words shown for 15 s on a
            # surface of their own at the bar's caption place, the bar raised meanwhile.)
            74: "text-box:framed/inventory-controls",
            75: "text-box",
            77: "set-value",
            78: "set-value:combined",
            79: "value-test",
            81: "text-box:wait",
            97: "event-flags:short",
            98: "event-flags:short-hotspot-cursor",
            99: "event-flags:hotspot-cursor",
            100: "bump-clock",
            101: "save-continue",
            102: "main-rendering:off",
            103: "main-rendering:on",
            104: "timer:start",
            105: "timer:stop",
            106: "event-flags:hotspot",
            107: "event-flags",
            108: "main-menu",
            109: "lose-game",
            110: "push-scene",
            111: "pop-scene",
            112: "win-game",
            113: "difficulty",
            114: "rotating-lock",  # (nd10: Jake's Locker / rotating lock puzzle)
            118: "password",
            119: "ordering",
            120: "add-item",
            121: "remove-item",
            # (Game 10's; game 11's data has none of 123, 124, 126 or 129: the inventory sound override, laid out as
            # game 12's; an item's enabling (item, disable, speak: 6 bytes); the view of an item (item and a
            # keep-as-viewed word: 4 bytes, not a scene change); the phone's two settings (a command word 0 to 3, not a
            # scene).)
            123: "item-remark",
            124: "item-enable",
            125: "pop-scene",
            126: "view-item/inventory-controls",
            128: "phone-pop-scene",
            129: "phone-setting/inventory-controls",
            130: "phone-info",
            131: "search-link",
            148: "screen-file",
            149: "set-volume",
            151: "play-sound:random",
            # (The frame-anchored sound, as games 3 to 5's: games 10 and 11 load and run it alike; no game's
            # data has one.)
            152: "play-sound:frame-anchor/title-strings",
            154: "stop-sound", 155: "stop-sound",
            159: "play-sound",
            161: "play-sound:flag",
            170: "set-clock",
            204: "override-lock",  # (nd10: EASY Override Lock Puzzle)
            208: "ordering:piano",
            209: "turning",
            211: "collision",
            # (213, 215, 231, 239 and 241 to 244 are game 10's, the only game of this form with them: the
            # tile move is game 12's record without its slot byte, the maze chase game 14's, the quiz game 12's; the
            # ring sort an earlier form of game 12's; the bead purse, the dots, the magnet maze and the grid map are
            # game 10's own.)
            213: "collision:tile-move",
            214: "ordering:keypad",
            215: "maze-chase",
            217: "pointer-light",
            218: "bul",
            224: "ordering:grid-keypad",
            228: "match",
            231: "quiz",
            234: "one-build",
            235: "multi-build",
            238: "memory",
            239: "sort/inventory-controls",
            241: "dots/inventory-controls",
            242: "magnet-maze/inventory-controls",
            243: "bead/inventory-controls",
            244: "gridmap/inventory-controls",
            245: "typing-quiz",
            246: "card-game",
        },
        # Offsets are from the start of the record's own data (after its name and type).
        # For the mechanics not built yet, which outcome is "solved" is inferred from its flag.
        # Text some mechanics show that the original keeps in its program, not in the game data. The
        # packager finds where each piece sits in the program (see program_texts.find_texts) and the
        # engine reads it from the packaged program; the text itself is written nowhere here.
        # Each entry: the pieces in the order the mechanic's code refers to them, as (name, shape).
        # Shapes: "format2" is a short pattern with two number places; "word" is a short text without spaces.
        # Controls beyond the mouse that games of this form use at all, so that a player with a touch
        # screen is offered them (DD-014). "arrows": no record reads the arrow keys.
        "controls": {"keyboard": True, "arrows": False},
        # Which sound channels carry voices, music and effects: fixed in the programs of this form,
        # and what the game's volume sliders act on. These are the three lists the original works from;
        # channels in none of them (14, 15, 16, 28) follow no slider.
        "sound_channels": {
            "voice": [12, 13, 30],
            "music": [0, 1, 2, 19, 26, 27, 29],
            "effects": [3, 4, 5, 6, 7, 8, 9, 10, 11, 17, 18, 20, 21, 22, 23, 24, 25, 31],
        },
        # (Game 10, told by its 398-byte summary: channel 3 is music, as in games 6 to 9; the
        # lists are otherwise game 11's.)
        "variants": [
            {"when": {"boot_summary_size": 398},
             "sound_channels": {
                 "voice": [12, 13, 30],
                 "music": [0, 1, 2, 3, 19, 26, 27, 29],
                 "effects": [4, 5, 6, 7, 8, 9, 10, 11, 17, 18, 20, 21, 22, 23, 24, 25, 31],
             }},
        ],
        # (The one-frame changes' pointers, game 10's: 13 the plain pointer, 14 around, 15 forward,
        # 16 back, 17 up, 18 down, 19 left, 20 right.)
        "record_pointers": {"13": "hotspot", "14": "around", "15": "forward", "16": "back", "17": "up", "18": "down",
                            "19": "left", "20": "right"},
        # Which pointer shapes of this form's games are arrows, and which way each points: what the game
        # shows over a place that moves the player or turns the view. (Every other shape is a hand or a glass over a
        # thing.) The modern view marks such places with its own arrows.
        "pointers": {
            "move": {"5": "around", "6": "left", "7": "right", "8": "forward", "9": "back", "10": "up",
                     "11": "down", "16": "turn-left", "17": "turn-right"},
            "classes": _classes_pairs(11),
        },
        "program_texts": {
            "match": [["time_format", "format2"], ["won", "word"], ["time_up", "word"]],
        },
        # (The telephone's and the cell phone's captions as games 6 to 9's, both in each program.)
        "program_texts_by_place": {"telephone": [dict(_TELEPHONE_CAPTIONS, names=["ringing", "dialing"])],
                                   "conditions": _CONDITION_ERROR, "sound": _FRAME_ANCHOR_ERROR,
                                   **_developer_texts("inventory_controls")},
        "puzzles": {
            "turning": {}, "ordering": {}, "ordering:piano": {}, "ordering:keypad": {}, "ordering:grid-keypad": {},
            "password": {"solved_at": 386, "exit_at": 534},
            "set-clock": {"solved_at": 662, "exit_at": 738},
            "collision": {"solved_at": 738, "exit_at": 814},
            "bul": {"solved_at": 2889, "exit_at": 2917},
            "match": {"solved_at": 1917},
            "one-build": {"solved_at": 3499},
            "multi-build": {"solved_at": 2248, "exit_at": 2555},
            "memory": {"solved_at": 5774},
            "typing-quiz": {},
            "card-game": {},
            "rotating-lock": {}, "override-lock": {},
            # (Game 10's.)
            "collision:tile-move": {"solved_at": 775, "exit_at": 851},
            "maze-chase": {"solved_at": 550, "exit_at": 626},
            "quiz": {"solved_at": 25, "exit_at": 129},
            "sort/inventory-controls": {"solved_at": 983, "exit_at": 1057},
            "dots/inventory-controls": {"solved_at": 915, "exit_at": 991},
            "magnet-maze/inventory-controls": {"solved_at": 1162, "exit_at": 1238},
            "bead/inventory-controls": {"solved_at": 1575, "exit_at": 1597},
            "gridmap/inventory-controls": {"solved_at": 1646, "exit_at": 1720},
        },
    },
    {
        # The first form with the later hashed archive. Much is as in the inventory_controls form, with the sound
        # records renumbered; replies to a character are records of their own, and there are things
        # to spend (money, fuel). A mechanic whose record is laid out differently from the inventory_controls form's
        # carries "/raycast-maze".
        "form": "raycast_maze",
        # The pointer shapes are those of the inventory_controls form, shape for shape: the same arrows in the same
        # places.
        "pointers": {
            "move": {"5": "around", "6": "left", "7": "right", "8": "forward", "9": "back", "10": "up",
                     "11": "down", "16": "turn-left", "17": "turn-right"},
            "classes": _classes_pairs(12),
        },
        "signature": {
            "archive": "CIF TREE HerInteractive",
            "archive_minor": 2,
            "boot_summary_size": 468,
            "boot_has": ("TASK", "UIIV", "UIRC", "RCPR", "RCLB"),
            "boot_lacks": ("MMIX",),
        },
        "records": {
            10: "scene-change",
            11: "scene-change:hotspot",
            12: "scene-change:frames-short",
            21: "scene-change:hotspot-same-view",
            22: "scene-change:frames", 23: "scene-change:frames", 24: "scene-change:frames", 25: "scene-change:frames",
            27: "scene-change:by-item",
            28: "interactive-video",
            29: "control-interface",
            32: "popup-prep",
            35: "reply",
            36: "reply:goodbye",
            40: "special-effect",
            51: "secondary-video",
            53: "movie",
            54: "overlay",
            55: "overlay:static-short",
            56: "overlay:animated-short",
            62: "conversation:cels",
            63: "conversation",
            68: "text-line",
            71: "list-entry:add", 72: "list-entry:delete", 73: "list-entry:mark",
            75: "text-box",
            77: "set-value",
            78: "set-value:combined",
            79: "value-test",
            81: "text-box:wait",
            94: "event-flags:hotspot",
            95: "event-flags",
            97: "event-flags:short",
            98: "event-flags:short-hotspot-cursor",
            99: "event-flags:hotspot-cursor",
            101: "save-continue",
            102: "main-rendering:off",
            103: "main-rendering:on",
            104: "timer-control/raycast-maze",
            108: "main-menu",
            109: "lose-game",
            110: "push-scene",
            111: "pop-scene",
            112: "win-game",
            113: "difficulty",
            119: "ordering",
            120: "add-item",
            121: "remove-item",
            123: "item-remark",
            125: "pop-scene",
            126: "view-item",
            128: "phone-pop-scene",
            132: "resource-use",
            141: "screen-file",
            148: "set-volume",
            149: "play-sound:flag",
            151: "play-sound:random",
            # (The frame-anchored sound, as games 3 to 5's, its two volumes taken as hundredths times 0.01 (games 3
            # to 5: over 100.0), in game 12; no game's data has one.)
            152: "play-sound:frame-anchor/title-strings",
            154: "stop-sound", 155: "stop-sound",
            159: "play-sound",
            160: "driving",
            161: "mini-golf",
            162: "sewing",
            163: "mirror-light",
            164: "board-game",
            165: "mind",
            166: "one-build/raycast-maze",
            167: "driving:chase",
            168: "car-position",
            203: "ripped-letter",
            209: "turning/raycast-maze",
            210: "safe-dial",
            211: "collision/raycast-maze",
            213: "collision:tile-move",
            214: "ordering:keypad/raycast-maze",
            220: "two-dial",
            231: "quiz",
            238: "memory/raycast-maze",
            239: "sort",
        },
        # "arrows": the driving records steer by the arrow keys as well as by the pointer.
        "controls": {"keyboard": True, "arrows": True},
        # (Game 12: the sound set-up's three lists, game 11's to the word; 14, 15, 16 and 28
        # in none.)
        "sound_channels": {
            "voice": [12, 13, 30],
            "music": [0, 1, 2, 19, 26, 27, 29],
            "effects": [3, 4, 5, 6, 7, 8, 9, 10, 11, 17, 18, 20, 21, 22, 23, 24, 25, 31],
        },
        # The purse's money sign, which the program writes before the amount: the text of the sign and the point it
        # writes for an amount below one, placed by its shape alone (one sign byte, then the point) in the program's
        # data, which its scrambled copies keep plain too; the text itself is written nowhere here.
        "program_texts_by_place": dict(_PURSE_SIGN, conditions=_CONDITION_ERROR, sound=_FRAME_ANCHOR_ERROR,
                                       **_developer_texts("raycast_maze"), **{"program-error": [_TOO_MANY_RECORDS]}),
        # The kinds whose outcomes sit inside their zones (driving, mini-golf, sewing, mirror-light) and
        # the one with a list of answers (two-dial) give no single place for "solved".
        "puzzles": {
            "turning/raycast-maze": {}, "ordering": {}, "ordering:keypad/raycast-maze": {}, "collision/raycast-maze": {}, "memory/raycast-maze": {},
            "driving": {}, "driving:chase": {}, "mini-golf": {}, "sewing": {}, "mirror-light": {}, "two-dial": {},
            "board-game": {"solved_at": 738, "exit_at": 763},
            "mind": {"solved_at": 53, "exit_at": 80},
            "one-build/raycast-maze": {"solved_at": 463, "exit_at": 488},
            "ripped-letter": {"solved_at": 1612, "exit_at": 1686},
            "safe-dial": {"solved_at": 929, "exit_at": 1005},
            "collision:tile-move": {"solved_at": 776, "exit_at": 852},
            "quiz": {"solved_at": 25, "exit_at": 129},
            "sort": {"solved_at": 2212, "exit_at": 2286},
        },
    },
    {
        # Shares the raycast_maze form's archive and boot summary; told apart by the music table in its boot data
        # and the two chunks of the raycast_maze form it lacks. One record plays every kind of sound, conversations
        # carry no text of their own, and most puzzles are new. A mechanic whose record is laid out
        # differently from the forms before carries "/phone-camera".
        "form": "phone_camera",
        # The pointer shapes, laid out anew from this form on (the same in games 13 to 16): thin arrows up, down,
        # left and right (6 to 9), a broad arrow back (10), broad arrows ahead and to either side (11 to 13), the two
        # turns of the view at its edge (17 right, 18 left), the arrow turning back (19, the way out of a close-up or a
        # puzzle) and the bent arrows ahead and round (20 right, 21 left).
        "pointers": {
            "move": {"6": "up", "7": "down", "8": "left", "9": "right", "10": "back", "11": "left", "12": "forward",
                     "13": "right", "17": "turn-right", "18": "turn-left", "19": "around", "20": "turn-right",
                     "21": "turn-left"},
            "classes": _classes_reordered("phone_camera"),
        },
        "signature": {
            "archive": "CIF TREE HerInteractive",
            "archive_minor": 2,
            "boot_summary_size": 468,
            "boot_has": ("TASK", "UIIV", "UIRC", "MMIX"),
            "boot_lacks": ("RCPR", "RCLB"),
        },
        "records": {
            10: "scene-change",
            11: "scene-change:hotspot",
            12: "scene-change:frames-short",
            21: "scene-change:hotspot-same-view",
            27: "scene-change:by-item/phone-camera",
            29: "control-interface",
            32: "popup-prep",
            35: "reply",
            36: "reply:goodbye/phone-camera",
            40: "special-effect",
            41: "secondary-video:movie/phone-camera",
            42: "secondary-video:fidget/phone-camera",
            43: "movie:random/phone-camera",
            46: "movie-random-control/phone-camera",
            47: "interactive-video/phone-camera",
            53: "movie",
            54: "overlay",
            55: "overlay:static-short",
            56: "overlay:animated-short",
            57: "conversation/phone-camera", 58: "conversation/phone-camera",
            71: "list-entry:add", 72: "list-entry:delete", 73: "list-entry:mark",
            77: "set-value",
            78: "set-value:combined",
            79: "value-test",
            81: "text-box:wait",
            95: "event-flags",
            97: "event-flags:short",
            98: "event-flags:short-hotspot-cursor",
            101: "save-continue",
            102: "main-rendering:off",
            103: "main-rendering:on",
            108: "main-menu",
            109: "lose-game",
            110: "push-scene",
            111: "pop-scene",
            112: "win-game",
            113: "difficulty",
            114: "rotating-lock",
            120: "add-item",
            121: "remove-item",
            125: "pop-scene",
            126: "view-item",
            128: "phone-pop-scene",
            129: "phone-signal",
            130: "phone-info",
            141: "screen-file",
            145: "play-sound/phone-camera",
            147: "set-volume",
            148: "stop-sound",
            166: "one-build/phone-camera",
            169: "step-objects",
            170: "word-find",
            171: "turning/phone-camera",
            172: "blocks",
            173: "pegs",
            174: "scale",
            175: "pachinko",
            176: "drop-sort",
            204: "override-lock",
            208: "ordering:piano/phone-camera",
            210: "safe-dial",
            214: "ordering:keypad/raycast-maze",
            235: "multi-build/phone-camera",
        },
        "controls": {"keyboard": True, "arrows": False},
        # (Game 13: the sound set-up's three lists, game 12's to the word; 14, 15, 16 and 28
        # in none.)
        "sound_channels": {
            "voice": [12, 13, 30],
            "music": [0, 1, 2, 19, 26, 27, 29],
            "effects": [3, 4, 5, 6, 7, 8, 9, 10, 11, 17, 18, 20, 21, 22, 23, 24, 25, 31],
        },
        "program_texts_by_place": dict(_PURSE_SIGN, conditions=_CONDITION_ERROR, **_developer_texts("raycast_maze"),
                                       # (as the raycast_maze form's, and its own warning)
                                       **{"program-error": [_TWO_CONVERSATIONS, _TOO_MANY_RECORDS]}),
        # Where these records keep their outcomes has not been worked out for the skip dialog.
        "puzzles": {
            "rotating-lock": {}, "one-build/phone-camera": {}, "step-objects": {}, "word-find": {}, "turning/phone-camera": {}, "blocks": {},
            "pegs": {}, "scale": {}, "pachinko": {}, "drop-sort": {}, "override-lock": {}, "ordering:piano/phone-camera": {},
            "safe-dial": {"solved_at": 929, "exit_at": 1005}, "ordering:keypad/raycast-maze": {}, "multi-build/phone-camera": {},
        },
    },
    {
        # The archive of the phone_camera form; its boot summary is 491 bytes: the late-night hour and flag
        # give way to the day's value, the end-of-day flag and hour and the waking hour. The films are renumbered
        # and laid out anew, the cell phone gives way to a desk telephone, and most puzzles are new. A mechanic
        # whose record is laid out differently from the phone_camera form's carries "/standalone-camera".
        "form": "standalone_camera",
        # The pointer shapes, laid out anew from this form on (the same in games 13 to 16): thin arrows up, down,
        # left and right (6 to 9), a broad arrow back (10), broad arrows ahead and to either side (11 to 13), the two
        # turns of the view at its edge (17 right, 18 left), the arrow turning back (19, the way out of a close-up or a
        # puzzle) and the bent arrows ahead and round (20 right, 21 left).
        "pointers": {
            "move": {"6": "up", "7": "down", "8": "left", "9": "right", "10": "back", "11": "left", "12": "forward",
                     "13": "right", "17": "turn-right", "18": "turn-left", "19": "around", "20": "turn-right",
                     "21": "turn-left"},
            "classes": _classes_reordered("standalone_camera"),
        },
        "signature": {
            "archive": "CIF TREE HerInteractive",
            "archive_minor": 2,
            "boot_summary_size": 491,
            "boot_has": ("TASK", "UIIV", "UIRC", "MMIX"),
            "boot_lacks": ("RCPR", "RCLB"),
        },
        "records": {
            10: "scene-change",
            11: "scene-change:hotspot",
            12: "scene-change:frames-short",
            26: "scene-change:two-way",
            27: "scene-change:by-item/phone-camera",
            29: "control-interface",
            32: "popup-prep",
            35: "reply",
            36: "reply:goodbye/phone-camera",
            40: "special-effect",
            41: "secondary-video:movie/standalone-camera",
            42: "movie:random/standalone-camera", 43: "movie:random/standalone-camera",
            44: "secondary-video:volume/standalone-camera",
            46: "movie-random-control/phone-camera",
            47: "interactive-video/standalone-camera",
            53: "overlay:rollover",
            54: "overlay",
            55: "overlay:static-short",
            57: "conversation/phone-camera", 58: "conversation/phone-camera",
            68: "text-line/standalone-camera",
            71: "list-entry:add",
            77: "set-value",
            79: "value-test",
            81: "text-box:wait",
            95: "event-flags",
            97: "event-flags:short",
            98: "event-flags:short-hotspot-cursor",
            100: "bump-clock",
            101: "save-continue",
            104: "timer-control/standalone-camera",
            108: "main-menu",
            109: "lose-game",
            110: "push-scene",
            111: "pop-scene",
            112: "win-game",
            113: "difficulty",
            114: "rotating-lock/standalone-camera",
            116: "telephone/standalone-camera",
            118: "password",
            120: "add-item",
            121: "remove-item",
            125: "pop-scene",
            126: "view-item",
            128: "phone-pop-scene",
            132: "resource-use",
            133: "camera",
            141: "screen-file",
            143: "play-sound:joined",
            144: "play-sound:several",
            145: "play-sound/phone-camera",
            147: "set-volume",
            148: "stop-sound",
            150: "movie-volume",
            159: "letter-grid",
            166: "build/standalone-camera",
            171: "turning/standalone-camera",
            177: "hangman",
            178: "adjust",
            179: "meter",
            180: "blocking",
            181: "paint",
            182: "decoder",
            203: "ripped-letter/standalone-camera",
            215: "maze-chase",
            224: "ordering:grid-keypad",
            228: "match/standalone-camera",
        },
        "controls": {"keyboard": True, "arrows": False},
        # (Game 14: the sound set-up's three lists, game 12's to the word.)
        "sound_channels": {
            "voice": [12, 13, 30],
            "music": [0, 1, 2, 19, 26, 27, 29],
            "effects": [3, 4, 5, 6, 7, 8, 9, 10, 11, 17, 18, 20, 21, 22, 23, 24, 25, 31],
        },
        # (And the matching puzzle's time left: its seconds and the puzzle record's own word after them.)
        "program_texts_by_place": dict(_PURSE_SIGN, conditions=_CONDITION_ERROR, **_developer_texts("raycast_maze"),
                                       **{"program-error": [_MOVIE_MULTI_EXEC, _TOO_MANY_RECORDS],
                                          # (as the raycast_maze form's; this game's sign is above 127 in its code page)
                                          "matching": [{"shape": r"^%2d%s$", "names": ["time_left"]}]}),
        # Where these records keep their outcomes has not been worked out for the skip dialog.
        "puzzles": {
            "rotating-lock/standalone-camera": {}, "password": {}, "letter-grid": {}, "build/standalone-camera": {}, "turning/standalone-camera": {}, "hangman": {},
            "adjust": {}, "paint": {}, "decoder": {}, "ripped-letter/standalone-camera": {}, "blocking": {},
            "maze-chase": {}, "ordering:grid-keypad": {}, "match/standalone-camera": {},
        },
    },
    {
        # Game 15 (2006). The summary of the standalone_camera form with the studio's web address and three places
        # fewer (701 bytes); the archive as the standalone_camera form's. New: more than one character to play (Nancy
        # and the Hardy brothers), each with an inventory of their own, so records that give, take or test items, or
        # change what the player has, name the character. Event flags are written as a count and the flags set. A
        # mechanic whose record is laid out differently from the standalone_camera form's carries "/two-characters"
        # (as game 15 reads them).
        "form": "two_characters",
        # The pointer shapes, laid out anew from this form on (the same in games 13 to 16): thin arrows up, down,
        # left and right (6 to 9), a broad arrow back (10), broad arrows ahead and to either side (11 to 13), the two
        # turns of the view at its edge (17 right, 18 left), the arrow turning back (19, the way out of a close-up or a
        # puzzle) and the bent arrows ahead and round (20 right, 21 left).
        "pointers": {
            "move": {"6": "up", "7": "down", "8": "left", "9": "right", "10": "back", "11": "left", "12": "forward",
                     "13": "right", "17": "turn-right", "18": "turn-left", "19": "around", "20": "turn-right",
                     "21": "turn-left"},
            "classes": _classes_reordered("two_characters"),
        },
        "signature": {
            "archive": "CIF TREE HerInteractive",
            "archive_minor": 2,
            "boot_summary_size": 701,
            # (The bar and the interface's panels give way to one description per character played, PCUI.)
            "boot_has": ("PCUI", "MMIX"),
            "boot_lacks": ("TASK",),
        },
        "records": {
            10: "scene-change",
            11: "scene-change:hotspot",
            12: "scene-change:frames-short",
            27: "scene-change:by-item/phone-camera",
            29: "control-interface/two-characters",
            32: "popup-prep",
            35: "reply",
            36: "reply:goodbye/phone-camera",
            40: "special-effect",
            42: "movie:random/standalone-camera",
            44: "secondary-video:volume/two-characters",
            46: "movie-random-control/two-characters",
            47: "interactive-video/two-characters",
            52: "overlay:multiframe-terse",
            53: "overlay:rollover",
            57: "conversation/phone-camera", 58: "conversation/phone-camera",
            68: "text-line/standalone-camera",
            71: "list-entry:add",
            75: "text-box",
            77: "set-value",
            78: "set-value:combined",
            79: "value-test",
            81: "text-box:wait",
            95: "event-flags/two-characters",
            97: "event-flags:short",
            98: "event-flags:short-hotspot-cursor",
            101: "save-continue",
            104: "timer-control/standalone-camera",
            # (Game 15: the record runner's case for 108 is game 14's going to the main
            # menu; its records, in the promotional scenes 8000 to 8015, have game 14's layout.)
            108: "main-menu",
            109: "lose-game",
            110: "push-scene",
            111: "pop-scene",
            112: "win-game",
            113: "difficulty",
            114: "rotating-lock/standalone-camera",
            118: "password",
            120: "add-item/two-characters",
            121: "remove-item/two-characters",
            # (The inventory sound override: game 12's item-remark layout, its spare byte after the item the
            # character, as game 15 has it.)
            123: "item-remark/two-characters",
            125: "pop-scene",
            126: "view-item",
            128: "phone-pop-scene",
            132: "resource-use/two-characters",
            134: "play-character",
            141: "screen-file",
            143: "play-sound:joined",
            145: "play-sound/phone-camera",
            147: "set-volume",
            148: "stop-sound",
            150: "movie-volume",
            166: "build/standalone-camera",
            171: "turning/standalone-camera",
            # (The breath meter of the snorkeling course, laid out as the standalone_camera form's meter.)
            179: "meter",
            181: "paint/two-characters",
            183: "magic-box",
            184: "escape-grid",
            185: "weight-sort",
            208: "ordering:piano/phone-camera",
            210: "safe-dial",
            231: "quiz/two-characters",
            243: "necklace",
        },
        "controls": {"keyboard": True, "arrows": False},
        # (Game 15: the sound set-up's three lists, against game 12's voice with 17 and 24
        # added, effects without them; 14, 15, 16 and 28 in none.)
        "sound_channels": {
            "voice": [12, 13, 17, 24, 30],
            "music": [0, 1, 2, 19, 26, 27, 29],
            "effects": [3, 4, 5, 6, 7, 8, 9, 10, 11, 18, 20, 21, 22, 23, 25, 31],
        },
        "program_texts_by_place": dict(_PURSE_SIGN, conditions=_CONDITION_ERROR, **_developer_texts("two_characters"),
                                       **{"program-error": [_MOVIE_MULTI_EXEC, _TOO_MANY_RECORDS]}),  # (as the raycast_maze form's)
        "puzzles": {
            "rotating-lock/standalone-camera": {}, "password": {}, "build/standalone-camera": {}, "turning/standalone-camera": {}, "paint/two-characters": {}, "magic-box": {},
            "escape-grid": {}, "weight-sort": {}, "ordering:piano/phone-camera": {}, "safe-dial": {}, "quiz/two-characters": {}, "necklace": {},
        },
    },
    {
        # Game 16 (2007). The archive's minor version is 3 and the boot summary 665 bytes; the
        # boot file is sparse: the inventory, menus, help and the interface's panels are in a second archive named by
        # the character's entry (PCUI), as panel descriptions. A record's conditions come before its own data (a
        # count, the conditions, and a 32-byte mark), and the types are renumbered: one class reads the scene changes
        # and event flags of types 11, 15 to 20, 25, 90 and 91 (as in the original). A mechanic whose own data is laid
        # out differently from the two_characters form's carries "/interface-panels".
        "form": "interface_panels",
        # The pointer shapes, laid out anew from this form on (the same in games 13 to 16, game 16 adding three more
        # at 51 to 53): thin arrows up, down, left and right (6 to 9), a broad arrow back (10), broad arrows ahead and
        # to either side (11 to 13), the two turns of the view at its edge (17 right, 18 left), the arrow turning back
        # (19, the way out of a close-up or a puzzle) and the bent arrows ahead and round (20 right, 21 left).
        "pointers": {
            "move": {"6": "up", "7": "down", "8": "left", "9": "right", "10": "back", "11": "left", "12": "forward",
                     "13": "right", "17": "turn-right", "18": "turn-left", "19": "around", "20": "turn-right",
                     "21": "turn-left", "51": "up", "52": "left", "53": "back"},
            "classes": _classes_reordered("interface_panels"),
        },
        "signature": {
            "archive": "CIF TREE HerInteractive",
            "archive_minor": 3,
            "boot_summary_size": 665,
            "boot_has": ("PCUI", "LVLN"),
            "boot_lacks": ("TASK", "INV"),
        },
        "records": {
            11: "scene-change:hotspot",
            15: "scene-change/interface-panels",
            16: "scene-change:frame/interface-panels",
            17: "scene-change:flag/interface-panels",
            18: "scene-change:flags/interface-panels",
            19: "scene-change:hotspot/interface-panels",
            20: "scene-change:spots/interface-panels",
            25: "scene-change:flags-spots/interface-panels",
            27: "hide-cursor/interface-panels",
            29: "control-interface/interface-panels",
            40: "special-effect/interface-panels",
            42: "movie:random/interface-panels", 43: "movie:random/interface-panels",
            44: "secondary-video:volume/two-characters",
            46: "movie-random-control/two-characters",
            47: "interactive-video/two-characters",
            48: "secondary-video:volume/interface-panels",
            52: "overlay:multiframe-terse",
            53: "overlay:rollover/interface-panels",
            35: "reply", 36: "reply:goodbye/phone-camera",
            57: "conversation/interface-panels", 58: "conversation/interface-panels",
            71: "list-entry:add", 72: "list-entry:add",
            75: "text-box", 81: "text-box:wait",
            77: "set-value",
            78: "set-value:combined",
            79: "value-test",
            90: "event-flags/two-characters",
            91: "event-flags:spots/interface-panels",
            101: "bump-clock/interface-panels",
            102: "save-continue/interface-panels",
            104: "timer-control/interface-panels",
            105: "screen-shot/interface-panels",
            109: "lose-game/interface-panels",
            110: "push-scene/interface-panels",
            111: "pop-scene/interface-panels",
            112: "win-game/interface-panels",
            113: "difficulty",
            114: "rotating-lock/interface-panels",
            116: "telephone/interface-panels",
            120: "add-item/interface-panels",
            121: "remove-item/two-characters",
            126: "view-item",
            132: "resource-use/two-characters",
            133: "camera",
            134: "play-character",
            143: "play-sound:joined",
            145: "play-sound/phone-camera",
            146: "sound-fade/interface-panels",
            147: "set-volume/interface-panels",
            148: "stop-sound/interface-panels",
            150: "movie-volume",
            160: "driving/interface-panels",
            167: "driving:chase/interface-panels",
            171: "turning/interface-panels",
            184: "escape-grid/interface-panels",
            186: "fox-geese",
            189: "quiz/interface-panels",
            192: "row-match",
            193: "fishing",
            194: "cooking",
            195: "minesweeper",
            196: "analog-clock",
            197: "text-scroll",
            198: "wolf-commands",
            199: "wolf-maze",
        },
        "controls": {"keyboard": True, "arrows": False},
        # (Game 16: the sound set-up's three lists, against game 12's voice with 24 added,
        # music without 26 and 27, effects without 17 and 24; 14 to 17 and 26 to 28 in none.)
        "sound_channels": {
            "voice": [12, 13, 24, 30],
            "music": [0, 1, 2, 19, 29],
            "effects": [3, 4, 5, 6, 7, 8, 9, 10, 11, 18, 20, 21, 22, 23, 25, 31],
        },
        # Text the game writes itself that its program keeps (the clock's form and its two marks of the day; the
        # conversation's form for a line with no words, which lies two after the message of a sheet's film that cannot
        # be opened), found by place in the scrambled program as for the later engines (see "program_texts_by_place"
        # below); the text itself is written nowhere here. Also the error of a sheet that cannot be opened and the
        # module after it, the file manager's text for a file not in the archive, and the archive's name (the text
        # after the cheat game's name form), the error routine's words where a type-57 line ends the program.
        # Of its interface library (Ndui.dll), kept as UTF-16: the form of an inventory button's count, and that of a
        # game value the panels show (its width and places the control's); games 17 and 18 the same.
        "library_texts_by_place": {"Ndui.dll": {"panel-values": [
            {"shape": r"^ %d $", "names": ["inventory_count"], "utf16": True},
            {"shape": r"^%0\*\.\*f$", "names": ["value_form"], "utf16": True},
        ]}},
        "program_texts_by_place": {
            "clock": [{"shape": r"^%d:%02d %s$", "names": ["twelve_hour"], "lead": ["am", "pm"]}],
            "conversation": [{"shape": r"^[A-Za-z ,]+\[%d\][A-Za-z ]+%s$", "names": ["cal_index"],
                              "trail": ["loaded", "missing_text"]},
                             {"shape": r"^[A-Za-z ]+%s: %s$", "names": ["no_sheet"], "trail": ["module"]},
                             {"shape": r"^[A-Z][a-z]+ [a-z]+ [a-z]+ [a-z]+ %s [a-z]+ %s$", "names": ["not_found"]},
                             {"shape": r"^%s%hd$", "names": [None], "trail": ["tree"]}],
            "save-date": _SAVE_DATE,
            "program-error": _PROGRAM_ERROR_PANELS,
            **_developer_texts("interface_panels"),
        },
        "puzzles": {
            "rotating-lock/interface-panels": {}, "turning/interface-panels": {}, "escape-grid/interface-panels": {}, "driving/interface-panels": {}, "driving:chase/interface-panels": {},
            "fox-geese": {}, "quiz/interface-panels": {}, "row-match": {}, "fishing": {}, "cooking": {}, "minesweeper": {},
            "analog-clock": {}, "wolf-maze": {}, "wolf-commands": {}, "telephone/interface-panels": {},
        },
    },
]

# Game 17 (2007): game 16's records and panels with a longer boot summary (686 bytes: a
# longer title field, the inventory's file named, a longer debug field), its own character entries (PCUI) and an EVNT
# chunk where game 16 has LVLN. Its records are read as game 16's; the record types it adds are not mapped here.
ENGINES.append({
    **{k: v for k, v in ENGINES[-1].items() if k not in ("form", "signature", "records", "puzzles")},
    "form": "character_boot_files",
    # (The pointer table as game 16's to 50; game 17's 51 is a puzzle's bent arrow and 52 the arrow up (lit: down), with
    # no 53, as its pointer art shows.)
    "pointers": {
        "move": {"6": "up", "7": "down", "8": "left", "9": "right", "10": "back", "11": "left", "12": "forward",
                 "13": "right", "17": "turn-right", "18": "turn-left", "19": "around", "20": "turn-right",
                 "21": "turn-left", "52": "up"},
        "classes": _classes_reordered("character_boot_files"),
    },
    # (Game 17: the sound set-up walks no lists; it gives channels 24 to 29 the voices, 0 to 5
    # the music and 6 to 23 the effects; 30 and 31 in none.)
    "sound_channels": {
        "voice": [24, 25, 26, 27, 28, 29],
        "music": [0, 1, 2, 3, 4, 5],
        "effects": list(range(6, 24)),
    },
    "signature": {
        "archive": "CIF TREE HerInteractive",
        "archive_minor": 3,
        "boot_summary_size": 686,
        "boot_has": ("PCUI", "EVNT"),
        "boot_lacks": ("TASK", "INV", "LVLN"),
    },
    "records": {**{k: v for k, v in ENGINES[-1]["records"].items() if k not in (27, 171)},
                # (Game 17's own: scenes run on named streams (21, 25, 26, 27, 93); the
                # cursor's hiding is 29 and the interface's control 34; an item's character is named, not
                # numbered; 171's turning is laid out anew.)
                21: "scene-change:stream/character-boot-files",
                37: "collection-control", 38: "collection-edit", 39: "collection-check",
                40: "fade-overlay",
                42: "movie:random/character-boot-files", 43: "movie:random/character-boot-files",
                44: "secondary-video/character-boot-files",
                47: "interactive-video/character-boot-files",
                57: "conversation/character-boot-files", 58: "conversation/character-boot-files",
                134: "play-character/character-boot-files",
                156: "rotating-lock/character-boot-files",
                187: "safe-dial/character-boot-files",
                171: "turning/character-boot-files",
                207: "drag-surface",
                202: "flash-memory",
                204: "escape/character-boot-files",
                203: "whack-it",
                201: "book-sort",
                166: "build/character-boot-files",
                208: "goldberg",
                206: "skee-ball",
                127: "phone-entry/character-boot-files",
                28: "item-click-flags",
                46: "movie-random-control/character-boot-files",
                205: "shovel-measure",
                200: "rain",
                25: "scene-change:flags-spots/character-boot-files",
                26: "begin-stream",
                27: "end-stream",
                92: "random-flag",
                93: "watch-stream",
                29: "hide-cursor/interface-panels",
                34: "control-interface/interface-panels",
                120: "add-item/character-boot-files",
                121: "remove-item/character-boot-files"},
    "puzzles": {**{k: v for k, v in ENGINES[-1]["puzzles"].items() if k != "turning/interface-panels"}, "rotating-lock/character-boot-files": {}, "safe-dial/character-boot-files": {}, "shovel-measure": {}, "turning/character-boot-files": {}, "drag-surface": {}, "flash-memory": {}, "escape/character-boot-files": {}, "whack-it": {}, "book-sort": {}, "build/character-boot-files": {}, "skee-ball": {}},
    # (As game 16's, with the clock's twenty-four-hour form, and the conversation's two errors as the program ends
    # (the error routine's): a sheet that cannot be opened, with the routine's module after it, and a film that cannot
    # be. The sheet's error gives as its reason the file manager's text for a file it cannot open: the four texts lie
    # in a row, the one for a file not found third, after the two for a damaged archive header.)
    "program_texts_by_place": {
        "clock": [{"shape": r"^%d:%02d %s$", "names": ["twelve_hour"], "lead": ["am", "pm"]},
                  {"shape": r"^%02d:%02d$", "names": ["twenty_four_hour"]}],
        "conversation": [{"shape": r"^[A-Za-z ]+%s: %s$", "names": ["no_sheet"], "trail": ["module"]},
                         {"shape": r"^[A-Za-z, ]+%d[A-Za-z ]+%s$", "names": ["no_film"]},
                         {"shape": r"^[A-Za-z ]+ - [a-z]+ %s$", "names": ["no_header"],
                          "trail": ["bad_header", "no_file", "no_data"]}],
        "save-date": _SAVE_DATE,
        "program-error": _PROGRAM_ERROR_CHARACTERS,
        "figures": _CHEAT_FIGURES,
    },
})


# Game 18 (2008): game 17's records in the later, flat archive (no compiled scripts; the boot file an entry of it).
# Its boot summary is game 17's without the two titles, the byte after them and the player's name (575 bytes),
# and its boot file has no start-up logo films (the splash is a scene). Its program makes only the record types
# below; a type whose read is game 17's keeps game 17's name, and one laid
# out differently from game 17's carries "/flat-archive".
_TYPES_READ_UNCHANGED = (15, 16, 17, 18, 19, 20, 21, 25, 26, 27, 28, 29, 34, 35, 36, 37, 38, 39, 40, 44, 46, 47, 52, 53, 57,
               58, 71, 72, 75, 77, 78, 79, 81, 90, 91, 92, 93, 101, 102, 104, 105, 109, 112, 113, 120, 121, 126, 127,
               134, 143, 145, 146, 147, 148, 150, 156, 171, 189, 197, 203, 207)
ENGINES.append({
    **{k: v for k, v in ENGINES[-1].items() if k not in ("form", "signature", "records", "puzzles")},
    "form": "flat_archive",
    # (Game 18's pointer table ends at 45, the glass again; no 46 to 53.)
    "pointers": {
        "move": {"6": "up", "7": "down", "8": "left", "9": "right", "10": "back", "11": "left", "12": "forward",
                 "13": "right", "17": "turn-right", "18": "turn-left", "19": "around", "20": "turn-right",
                 "21": "turn-left"},
        "classes": _classes_reordered("flat_archive"),
    },
    # (Game 18: game 17's set-up, 24 to 29 the voices, 0 to 5 the music, 6 to 23 the effects.)
    "sound_channels": {
        "voice": [24, 25, 26, 27, 28, 29],
        "music": [0, 1, 2, 3, 4, 5],
        "effects": list(range(6, 24)),
    },
    "signature": {
        "archive": "CIF FILE HerInteractive",
        "archive_minor": 3,
        "boot_summary_size": 575,
        "boot_has": ("PCUI", "EVNT"),
        "boot_lacks": ("TASK", "INV", "LVLN"),
    },
    "records": {**{k: v for k, v in ENGINES[-1]["records"].items() if k in _TYPES_READ_UNCHANGED},
                31: "u-turn",
                42: "movie:random/flat-archive", 43: "movie:random/flat-archive",
                54: "overlay:random-color",
                108: "puzzle-data:clear",
                114: "save-named",
                115: "load-named",
                151: "sound-fade:volume",
                157: "telephone/flat-archive",
                166: "build/flat-archive",
                168: "sentry-mover",
                179: "timer-meter",
                181: "paint/flat-archive",
                188: "chat",
                190: "override-lock/flat-archive",
                199: "text-scroll:counted",
                209: "typewriter-text",
                210: "sentry",
                211: "scopa",
                212: "stake-out",
                213: "graph",
                214: "dance"},
    "puzzles": {"rotating-lock/character-boot-files": {}, "turning/character-boot-files": {}, "quiz/interface-panels": {}, "whack-it": {}, "drag-surface": {},
                "build/flat-archive": {}, "telephone/flat-archive": {}, "timer-meter": {}, "paint/flat-archive": {}, "chat": {}, "override-lock/flat-archive": {},
                "sentry": {}, "scopa": {}, "stake-out": {}, "dance": {}},
    # (The clock's forms and marks as game 17's, taken from game 18's program; game 17's conversation messages are
    # not taken for game 18. The record loader's and the record runner's warnings as games 16's and 17's.)
    "program_texts_by_place": {
        "clock": [{"shape": r"^%d:%02d %s$", "names": ["twelve_hour"], "lead": ["am", "pm"]},
                  {"shape": r"^%02d:%02d$", "names": ["twenty_four_hour"]}],
        "save-date": _SAVE_DATE,
        "program-error": [_WRONG_SIZE, _MULTI_EXEC],
        "figures": _CHEAT_FIGURES_WITH_SOUNDS,
    },
})


# The types' registered names, which the scripted engines' scripts are told a value's metatable is. Every program lays
# them out in one run, in the order it registers them, from the record maker's (the only text of its shape: two
# capitals, a point, two capitals) to the window's start-up. Each is found by its letter shape, walking from a text
# whose shape is found once in the program: the record kinds forward from the record maker's, in each engine's own
# order; the rectangle just before its helper, which lies just before the sound channel's, and the point the first of
# its shape after that channel; the color just before its helper, walking back from a later text found once (games 26 to
# 31 the physics body's, game 32 the scale-turn-move helper's, games 22 to 25 and 01R forward from the conversation
# reply's, whose conversation object lies just before it); the vector and the matrix each just after its helper, the ref
# just after its helper (the second of that shape after the matrix, the key's helper the first). The animator's names
# (games 29 to 32) lie after the overlay combiner's, the process kind's just before the integer grid's (games 30 to 32).
def _ty(rest):
    return r"^[A-Z]{2}\." + rest + "$"


def _kind_ar(letters):
    return _ty(r"[A-Z][a-z]{%d}[A-Z]{2}" % (letters - 1))


def _helper(letters):
    return _ty(r"[A-Z][a-z]{%d}[A-Z][a-z]{5}" % (letters - 1))


def _track(letters):
    return _ty(r"[A-Z][a-z]{7}[A-Z][a-z]{%d}[A-Z][a-z]{4}" % (letters - 1))


_TY_SEVEN, _TY_FIVE, _TY_SIX = _ty(r"[A-Z][a-z]{6}"), _ty(r"[A-Z][a-z]{4}"), _ty(r"[A-Z][a-z]{5}")
_TY_SHORT_LONG = _ty(r"[A-Z][a-z]{3}[A-Z][a-z]{2}[A-Z]{2}")
# (The record kinds in each engine's order after the record maker's.)
_TY_KINDS = {
    "sequencer_script": [["nav_logic", _ty(r"[A-Z][a-z]{2}[A-Z][a-z]{4}")], ["summary", _TY_SEVEN], ["overlay", _TY_SEVEN],
         ["movie", _TY_FIVE], ["sound", _kind_ar(5)], ["convo", _kind_ar(5)], ["text", _kind_ar(4)],
         ["override", _kind_ar(8)], ["particle", _kind_ar(8)]],
    "area_manager_script": [["nav_logic", _ty(r"[A-Z][a-z]{2}[A-Z][a-z]{4}")], ["summary", _TY_SEVEN], ["overlay", _TY_SEVEN],
         ["movie", _TY_FIVE], ["sound", _kind_ar(5)], ["xsheet", _kind_ar(6)], ["text", _kind_ar(4)],
         ["override", _kind_ar(8)], ["particle", _kind_ar(8)], ["anim_overlay", _TY_SHORT_LONG],
         ["transformer", _kind_ar(11)]],
    "autotext_boot_script": [["hotspot", _TY_SEVEN], ["summary", _TY_SEVEN], ["overlay", _TY_SEVEN], ["movie", _TY_FIVE],
         ["sound", _kind_ar(5)], ["xsheet", _kind_ar(6)], ["override", _kind_ar(8)], ["particle", _kind_ar(8)],
         ["physics", _kind_ar(7)], ["anim_overlay", _TY_SHORT_LONG], ["transformer", _kind_ar(11)], ["timer", _kind_ar(5)],
         ["text", _kind_ar(4)], ["sink", _kind_ar(4)], ["button", _kind_ar(6)], ["edit_box", _TY_SHORT_LONG],
         ["radio_button", _ty(r"[A-Z][a-z]{4}[A-Z][a-z]{5}")], ["check_box", _ty(r"[A-Z][a-z]{4}[A-Z][a-z]{2}")],
         ["slider", _TY_SIX]],
}
_TY_KINDS["arx_scripts"] = _TY_KINDS["sequencer_script"][:] + [["flashlight", _kind_ar(10)], ["anim_overlay", _TY_SHORT_LONG]]
_TY_KINDS["sequencer_script"] = _TY_KINDS["sequencer_script"] + [["anim_overlay", _TY_SHORT_LONG]]
_TY_KINDS["dict_script"] = _TY_KINDS["autotext_boot_script"]
_TY_KINDS["loose_scripts"] = [entry for entry in _TY_KINDS["autotext_boot_script"] if entry[0] != "physics"]
# (The vector, the matrix and the ref after their helpers; the key's helper has the ref helper's shape.)
_TY_VALUES = [[None, _helper(6)], ["vector", _TY_SIX], [None, _helper(6)], ["matrix", _TY_SIX], [None, _helper(3)],
              [None, _helper(3)], ["ref", _ty(r"[A-Z][a-z]{2}")]]


# (The fatal error of a change of scene naming a stream that is not running, the stream named in its blank, and its
# box's title, which lies just after it: games 19 to 25, 01R, D01 and D02.)
_SCENE_CHANGE_TEXTS = {
    "scene-change": [
        {"shape": r"^[A-Z][a-z]{4} [a-z]{2} [a-z]{6} [a-z]{3} [a-z]{5} [a-z]{2} [a-z] [a-z]{6} [a-z]{4} [a-z]{2} [a-z]{3} "
                  r"[a-z]{7}: %s$", "names": ["not_running"],
         "near_after": [["not_running_title", r"^[A-Z][a-z]{6} [A-Z][a-z]{4} [A-Z][a-z]{5}$"]]},
    ],
}


# (The error `Message:Send` raises for a verb the interface library does not know, named in its blank: games 19,
# 21, 22, D01 and D02.)
_MESSAGE_TEXTS = {
    "message-errors": [
        {"shape": r"^[A-Z][a-z]{5} [a-z]{4} '%s' [a-z]+$", "names": ["action_type"]},
        # (And the error a script's sending from the interface's side raises when no control's event is being
        # handled: the first Dossier game raises it (the engine's lua/prelude/41_interface_messages.lua, `Message:Send`).)
        {"shape": r"^[A-Z][a-z]{6} [a-z]{4} [a-z]{4} [A-Z]{2} [a-z]{3} [a-z]{2} [a-z]{4}'[a-z] [a-z]{4} [a-z]{4} [a-z] "
                  r"[a-z]{7}$", "names": ["not_control"]},
        # (And the error a message's text raises when it is a name the game's text table lacks and no last value no
        # is given: the loader's name is looked up so (lua/prelude/41_interface_messages.lua, `Message:Send`).)
        {"shape": r"^[A-Z][a-z]{7} [a-z]{9} '%s' [a-z]+$", "names": ["autotext"]},
    ],
    # (What a text record shows for a name its game's text table lacks, the name filled in, as games 26 to 32's
    # "text" place: games 22 to 25, 01R and D01.)
    "text": [
        {"shape": r"^[A-Z][a-z]{6} [a-z]{4}: %s$", "names": ["autotext_missing"]},
        # (And the error a text record given a background raises as it is made when its words are not laid left and
        # top on one unwrapped line: games 22 to 25 and 01R (the engine's lua/prelude/27_stream_depths_and_pointer.lua, `AR.Text`).)
        {"shape": r"^[A-Z][a-z]{9} [a-z]{4} [a-z]{5} [a-z]{4} [a-z]{4}/[a-z]{3} [a-z]{7}, [a-z]{3} [a-z]{7} [a-z]{4}$",
         "names": ["background_align"]},
    ],
    # (The error a record's Reset raises for a kind that cannot be reset: games 19 to 21, D01 and D02 (the engine's
    # lua/prelude/22_record_methods.lua, `Reset`); games 22 to 25 and 01R hold it too.)
    "reset-errors": [
        {"shape": r"^[A-Z][a-z]+ [a-z]+ [A-Z]{2}$", "names": ["refused"], "may_lack": True},
    ],
}

# (The error setting `Cursor.currentInv` to anything but nothing raises: games 20 to 25, 01R and D02. Game 19 and
# the first Dossier game have no such setter.)
_CURSOR_TEXTS = {
    "cursor-errors": [
        {"shape": r"^[A-Z][a-z]+ [a-z]+ [a-z]{2} [a-z]+ [a-z]+ [a-z]{2} [a-z]+\. [A-Z][a-z]{2} "
                  r"[A-Z][a-z]+:[A-Z][a-z]+(?:[A-Z][a-z]+){2}\(\.\.\.\) [a-z]{2} [a-z]+ [a-z]{2} [a-z]+\.$",
         "names": ["current_inv"]},
    ],
}

# (The errors of the Save table's methods that take a saved game's name:
# a text name the game's text table lacks, and a name no game may be saved under, each for Save:Game, then
# SetAutosaveName, DeleteGame, RenameGame and CheckSaveExists, in the order they lie. Games 22 to 25, 01R and D02
# hold all five of each; game 21 the first three; games 19 and 20 the first alone.)
_SAVE_NAME_TEXTS = {
    "save-name-errors": [
        {"shape": r"^[A-Z][A-Za-z]+ [a-z]{4} [a-z]{8} [a-z]{9} '%s' [a-z]{4} [a-z]{3} [a-z]{5}$",
         "names": ["game_text", "autosave_text", "delete_text", "rename_text", "exists_text"], "up_to": True},
        {"shape": r"^[A-Z][A-Za-z]+ [a-z]{4} [a-z]{4} [a-z]{4} '%s' [a-z]{2} [a-z]{2} [a-z]{7} [a-z]{4}$",
         "names": ["game_name", "autosave_name", "delete_name", "rename_name", "exists_name"], "up_to": True},
    ],
}


def _type_texts(form):
    rules = [
        {"shape": _ty(r"[A-Z]{2}"), "names": ["ar"], "near_after": _TY_KINDS.get(form, _TY_KINDS["sequencer_script"])},
        # (The sound channel's type name, which a sound's making checks its channel for, the rectangle's and the
        # point's beside it.)
        {"shape": _ty(r"[A-Z][a-z]{4}[A-Z][a-z]{6}"), "names": ["sound_channel"],
         "near_before": [["rect", _ty(r"[A-Z][a-z]{3}")], [None, _helper(4)]], "near_after": [["point", _TY_FIVE]]},
    ]
    if form in ("phase_engine_script", "filter_ar_script", "area_manager_script"):
        # (Games 21, 22 to 25, 01R and the second Dossier game: the physics kind, after the particle's (game 20 has
        # none).)
        rules.append({"shape": _kind_ar(7), "names": ["physics"]})
    if form == "area_manager_script":
        # (Games 24 and 25: the timer kind, just after the transformer's.)
        rules.append({"shape": _kind_ar(11), "names": [None], "near_after": [["timer", _kind_ar(5)]], "gap": 0})
    if form in ("sequencer_script", "phase_engine_script", "arx_scripts", "filter_ar_script", "area_manager_script"):
        rules += [
            {"shape": _ty(r"[A-Z][a-z]{4}[A-Z][a-z]{7}"), "names": ["convo_response"],
             "near_before": [["convo_object", _TY_FIVE]], "near_after": [["color", _TY_FIVE]]},
            {"shape": _helper(10), "names": [None], "near_before": [["vector", _TY_SIX], ["matrix", _TY_SIX]],
             "near_after": [[None, _helper(3)], ["ref", _ty(r"[A-Z][a-z]{2}")]]},
        ]
    elif form == "loose_scripts":
        rules.append({"shape": _ty(r"[A-Z]{3}[A-Z][a-z]{5}"), "names": [None],
                      "near_before": [["color", _TY_FIVE], [None, _helper(5)]],
                      "near_after": [["srt", _ty(r"[A-Z]{3}")]] + _TY_VALUES[4:]})
    else:
        rules.append({"shape": _ty(r"[A-Z][a-z]{6}[A-Z][a-z]{3}"), "names": [None],
                      "near_before": [["color", _TY_FIVE], [None, _helper(5)]], "near_after": _TY_VALUES, "gap": 12})
    if form in ("autotext_boot_script", "dict_script", "loose_scripts"):
        # (The overlay combiner and the animator, games 29 to 32; the process kind and the integer grid, 30 to 32.)
        rules.append({"shape": _ty(r"[A-Z][a-z]{6}[A-Z][a-z]{7}"), "names": ["overlay_combiner"],
                      "near_after": [["animator", _ty(r"[A-Z][a-z]{7}")], ["animator_stage", _ty(r"[A-Z][a-z]{7}[A-Z][a-z]{4}")],
                                     ["alpha_track", _track(5)], ["color_track", _track(5)], ["scale_track", _track(5)],
                                     ["rotation_track", _track(8)], ["translation_track", _track(11)]]
                      + ([["polar_track", _track(5)]] if form == "loose_scripts" else [])})
    if form in ("dict_script", "loose_scripts"):
        rules.append({"shape": _ty(r"[A-Z][a-z]{2}[A-Z][a-z]{3}[A-Z]{2}"), "names": ["int_grid"],
                      "near_before": [["process", _kind_ar(7)]]})
    return {"types": rules}


# Text of the games' own interface library (Ndui.dll, at the installation's root), placed by shape as a program's is
# and read from the library packaged whole beside the program (package.py, "group_files"): a panel's refusal of a
# control added before its background, and of a background added after a control; a field set on a panel that it
# does not have; and its maker of things not a function.
_PANEL_TEXTS = {"Ndui.dll": {"panel-errors": [
    {"shape": r"^[A-Z][a-z]{3} [a-z]{3} [a-z]{10} [a-z]{2} [a-z]{5} [a-z]{6} [a-z]{6} [a-z] [a-z]{7}$",
     "names": ["background_first"]},
    {"shape": r"^[A-Z][a-z]{9} [a-z]{6} [a-z]{7} [a-z]{4} [a-z]{2} [a-z]{5} [a-z]{6} [a-z]{3} [a-z]{5} [a-z]{7}$",
     "names": ["background_after"]},
    {"shape": r"^[A-Z][a-z]{5} [a-z]{2} [a-z]{3} [a-z]{4} [a-z]{5} %s$", "names": ["no_field"]},
    {"shape": r"^[a-z]{5} '[a-z]{6}[A-Z][a-z]{5}' [a-z]{4} [a-z]{2} [a-z] [a-z]{8}$", "names": ["maker_function"]},
]}}

# The interface library's form of a value shown as text (its words before and after it, the value with the
# control's width and places), which the scripted games' prelude fills (KrolBoot.varStaticText). The libraries of
# games 19 to 22 and the Dossier games keep it as UTF-16, those of 23 on as narrow text: read either way.
_READ_OUT_TEXTS = {"read-out": [{"shape": r"^%s%0\*\.\*f%s$", "names": ["value_form"], "utf16": "or_narrow"}]}
_PANEL_TEXTS = {"Ndui.dll": dict(_PANEL_TEXTS["Ndui.dll"], **_READ_OUT_TEXTS)}
