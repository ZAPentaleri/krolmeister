# Part of the Krolmeister Project (2019-2026).
"""The forms of the games whose logic is in scripts; see __init__.py."""

import struct

from krolmeister_extract import lzss
from krolmeister_extract.ciftree import CifTree

from .chunk_engines import *  # noqa: F401,F403  (its names, private ones too: see its __all__)

__all__ = ['_X_SC', '_XY_SC', '_XY', '_PLACE', '_SLAVE', '_convo_texts', '_DRAW_TEXTS', '_POINT_RECT_ERRORS',
           '_MAKER_TEXTS', '_LOADSAVE_WHERE', '_scripted_texts', '_SET_AR', '_HS_FIELD', '_SET_SLIDER', '_UPPER',
           '_SET_HOTSPOT', '_SET_BOX', '_SET_RADIO', '_SET_EDIT', '_SET_GRID', '_CAP4', '_SET_OVERLAY', '_BOX_FIELDS',
           '_interface_texts', '_inventory_texts', '_record_texts', '_SCRIPT_POINTERS', '_SCRIPT_POINTERS_KIT',
           '_engine']


# The first engine known for the games that are found objects and pairs of them, with a strip of tools along
# the bottom: its main archive is in the later format and holds these compiled scripts of the engine's own.
ENGINES.append({
    "form": "arx_scripts",
    "signature": {
        "archive": "CIF FILE HerInteractive",
        "scripts": ("Boot", "ARx", "BadgeMatch", "Parallax"),
    },
    "records": {},
    "controls": {"keyboard": True},
    "library_texts_by_place": _PANEL_TEXTS,
    # Text the makers' hidden cheat dialog and their figures over the game show, which the original keeps in
    # its program. The program's code is scrambled by its wrapper, but its text is not, so the packager finds
    # where each piece sits by its place in the program's data and the engine reads it from the packaged
    # program; the text itself is written nowhere here. Two ways of placing a piece: beside a name that the
    # game's own scripts use too (the pieces that come straight "after" or "before" it, in order), or by the
    # "shape" of its number places alone (a pattern that names no word of it), which must fit one text only.
    "program_texts_by_place": {
        "cheat-lists": [
            {"after": "CheatInvList", "names": ["mark_on", "mark_off"]},
            {"after": "CheatVarList", "names": ["number_row", "number"]},
            {"after": "CheatVarValEditBox", "names": ["whole_number"]},
        ],
        "item-details": [
            {"before": "InvButton", "names": ["type_label", "scene_label", "index_label", "viewable", "run_scene",
                                              "table_index", "keep_in_hand"]},
        ],
        "stream-details": [
            {"shape": r"^(?:[A-Za-z]+:<n>){3}[A-Za-z]+:$", "names": ["labels"]},
            {"shape": r"^%d<n>%s<n>%\.2f<n>%s$", "names": ["values"]},
        ],
        "figures": [
            {"shape": r"^[A-Z](?:%02hd:){2}%02hd [A-Za-z]+%-5\.1f$", "names": ["clock_and_rate"], "lead": ["frame", "paused"]},
            {"shape": r"^[A-Za-z]+: %3d %3d$", "names": ["pair"]},
            {"shape": r"^[A-Z](?:%02hd:){2}%02hd [A-Za-z]+: %03d %03d  %s$", "names": ["clock_and_frames"],
             "trail": ["out_of_place"]},
            {"shape": r"^\.%i$", "names": ["part"], "lead": ["starting"], "trail": ["join", "of"]},
            {"shape": r"^%s - %s %d%%$", "names": ["sound"]},
        ],
        # (The error a number divided by a vector raises.)
        "vector-errors": [
            {"shape": r"^[A-Z][a-z]+ [a-z]+ [a-z] [a-z]+ [a-z]+ [a-z] [a-z]+$", "names": ["scalar_divide"]},
            # (And the error two vectors of different counts raise in arithmetic.)
            {"shape": r"^[A-Z][a-z]+ 1 [a-z]+ %i [a-z]+ [a-z]+ [a-z]+ 2 [a-z]+ %i [a-z]+$", "names": ["dimensions"]},
            # (And the error a vector's + or - raises on a value that is not a vector, with the vector's type name
            # just after its helper's, as games 22 to 25 and 01R's.)
            {"shape": r"^[A-Z][a-z]+ [a-z]+ %i [a-z]+ [a-z]+ [a-z]+ [a-z]+ %s$", "names": ["no_metatable"]},
            {"shape": r"^[A-Z]{2}\.[A-Z][a-z]{3}[n-z][a-z][A-Z][a-z]{5}$", "names": [None],
             "near_after": [["vector_type", r"^[A-Z]{2}\.[A-Z][a-z]+$"]]},
        ],
        **_type_texts("arx_scripts"), **_MESSAGE_TEXTS, **_SCENE_CHANGE_TEXTS,
    },
})


# Later engines of the scripted kind. Their signatures are the engine-level scripts their games hold and the
# neighboring games do not all hold, so that a game is only taken for one of these when it has the whole set.
#
# "sequencer_script" (game 19): like "arx_scripts", its engine-level scripts use TitleCase names without the _SC
# suffix. It shares D01's "Boot" script but not ARx, BadgeMatch or Parallax; instead it has SEQUENCER, Inventory,
# Journal and Options. nd19 is the only known game. nd20 (game 20, 2009) does not belong here: it holds BOOT_SC and
# FILTERAR_SC and runs on "filter_ar_script", as D02 does.
#
# Its signature is Boot + SEQUENCER. "ARx" is excluded to guard against D01 (which also has Boot), though
# D01 does not hold SEQUENCER, so the pairing already suffices.
#
# (Shapes some of the rules below share: a script's name, a two-part name, a place in the program.)
_X_SC = r"^[A-Z][a-z]+_[A-Z]{2}$"
_XY_SC = r"^[A-Z][a-z]+[A-Z][a-z]+_[A-Z]{2}$"
_XY = r"^[A-Z][a-z]+[A-Z][a-z]+$"
_PLACE = r"^[A-Z][a-z]+[A-Z][a-z]+::[A-Z][a-z]+$"
_SLAVE = r"^[A-Z][a-z]+ [a-z]+ [a-z]+ '[A-Z][A-Za-z]+' [a-z]+ [a-z] [a-z]{5} [A-Z]{2}$"


# Text of the program's own for its conversations (ConvoResponse and the conversation record), found by place as for
# "arx_scripts" (see there): the errors a reply's making raises (each a Lua error in the script that makes it) and the
# next texts in order, the errors of the record's fields, the reply text missing and the choice out of range, and the
# fatal error when a conversation has no reply and no default, with its title and the two texts after it. That fatal
# error holds a line break, so its rule takes texts with breaks in them. The record's OnDone error is in games 19
# and 20's programs only (game 21's rules leave it out; the second Dossier game's program has none).
def _convo_texts(with_function_error):
    rules = [
        {"shape": r"^[A-Z][a-z]+ [a-z]+ [a-z]+ [a-z] [A-Z][a-z]+[A-Z][a-z]+ [a-z]+ [a-z] [a-z]+$", "names": ["not_table"],
         "trail": ["sounds_empty", "sounds_kind", "on_finished_name", "on_finished_empty", "active_kind", "active_error"]},
        {"after": "ConvoDialog", "names": ["field_missing", "field_table", "field_string"]},
        {"shape": r"^[a-z]+ %s [a-z]+ [a-z]+ [a-z] [a-z]+ [a-z]+ [a-z] [a-z]+$", "names": ["field_table_or_string"]},
        {"shape": r"^[A-Z][a-z]+ [a-z]+ - [a-z]+ [a-z]+ [a-z]+ [a-z]+$", "names": ["invalid_choice"], "lead": ["missing_text"]},
        {"shape": r"^[A-Z][a-z]+(?: [a-z]+){5},(?: [a-z]+){9}\.\r\n[A-Z][a-z]+: $", "names": ["no_responses"],
         "trail": ["no_responses_title", "cc_name", "missing_convo_text"], "breaks": True},
        # (The fatal error of a talking sheet that cannot be opened and the title it and the choice out of range are
        # shown under, the two lying together.)
        {"shape": r"^[A-Z][a-z]+ [a-z]+ [a-z]+ [A-Z][A-Z][a-z]+ [a-z]+ %s: %s$", "names": ["no_sheet"],
         "trail": ["no_sheet_title"]},
    ]
    if with_function_error:
        rules.append({"shape": r"^[a-z]+ %s [a-z]+ [a-z]+ [a-z] [a-z]{8}$", "names": ["field_function"]})
    return {"convo-errors": rules}


# (The error Draw:Circle raises given no circle (a table with its center and radius), shared by the programs of games
# 20, 21, 22 and the second Dossier game; game 19's and the first Dossier game's have no circle and no such text.)
_DRAW_TEXTS = {
    "draw-errors": [
        {"shape": r"^[A-Z][a-z]+ [a-z]+ [a-z]+ [a-z] [a-z]+ \([a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+\)$",
         "names": ["not_circle"]},
    ],
}

# (The errors Point:New and Rect:New raise given a count of values they are not made from, the count filled in, shared
# by the programs of games 20, 21, 22 and the second Dossier game; game 19's and the first Dossier game's have
# neither.)
_POINT_RECT_ERRORS = [
    {"shape": r"^\.%i$", "names": ["part"], "lead": ["starting"], "trail": ["join", "of"]},
    # (Games 21 and 22's figures: the program's version and the scene line, with a movie line's two pieces before it;
    # the clock and rate; the interface's and the viewport's pointer, with the Fast Convo mark after it; the day's
    # clock; a sound's line. Games 23, 24 and 01R's figures are game 22's; game 25's first line has the played person's
    # name before the scene line in place of the version, its rule below, the clock's text after it.)
    {"shape": r"^[A-Z]%d  %s$", "names": ["version_scene"], "lead": ["frame", "paused"], "may_lack": True},
    {"shape": r"^%s  %s$", "names": ["name_scene"], "lead": ["frame", "paused"], "may_lack": True,
     "then": [r"^[A-Z](?:%02hd:){2}%02hd [A-Za-z]+%-5\.1f$"]},
    {"shape": r"^[A-Z](?:%02hd:){2}%02hd [A-Za-z]+%-5\.1f$", "names": ["clock_and_rate"]},
    {"shape": r"^[A-Z]{2} [a-z]{2}: %3d %3d, [A-Z]{2} [a-z]{2}: %3d, %3d$", "names": ["pointers"],
     "trail": ["fast_convo"]},
    {"shape": r"^[A-Z](?:%02hd:){2}%02hd  %s$", "names": ["day_clock"]},
    {"shape": r"^%s - %s %d%%$", "names": ["sound"]},
    # (The program's file version, which its first line counts from: the version resource's FileVersion string.)
    {"version": "FileVersion", "names": ["file_version"]},
]

_MAKER_TEXTS = {
    "maker-errors": [
        {"shape": r"^[A-Z][a-z]+ [a-z]{3} [a-z]{4} [a-z]{2} [a-z]{4} [a-z]{4} [0-9] [a-z]+ [a-z]{2} [a-z] [a-z]+ [a-z]{2} "
                  r"[a-z]+, %i [a-z]+\.$", "names": ["point_count"]},
        {"shape": r"^[A-Z][a-z]+ [a-z]{3} [a-z]{4} [a-z]{2} [a-z]{4} [a-z]{4} [0-9] [a-z]+ [a-z]{2} [0-9] [a-z]+, [a-z]{3} "
                  r"%i [a-z]+\.$", "names": ["rect_count"]},
    ],
}


ENGINES.append({
    "form": "sequencer_script",
    "signature": {
        "archive": "CIF FILE HerInteractive",
        "scripts": ("Boot", "SEQUENCER"),
        "scripts_lacking": ("ARx",),
    },
    "records": {},
    "controls": {"keyboard": True},
    "library_texts_by_place": {"Ndui.dll": _READ_OUT_TEXTS},
    # (And the error two vectors of different counts raise in arithmetic (as the first Dossier game's), and its Game
    # table's (a difficulty neither of the two, a field it does not have, as the second Dossier game's). And
    # Save:Game's two name errors (see `_SAVE_NAME_TEXTS`; the first pair alone, as in game 20).)
    "program_texts_by_place": dict(_convo_texts(True), **_type_texts("sequencer_script"), **_MESSAGE_TEXTS, **_SCENE_CHANGE_TEXTS, **_SAVE_NAME_TEXTS, **{
        "vector-errors": [
            {"shape": r"^[A-Z][a-z]+ 1 [a-z]+ %i [a-z]+ [a-z]+ [a-z]+ 2 [a-z]+ %i [a-z]+$", "names": ["dimensions"]},
            # (A number divided by a vector, and a vector's + or - on a value that is not a vector.)
            {"shape": r"^[A-Z][a-z]+ [a-z]+ [a-z] [a-z]+ [a-z]+ [a-z] [a-z]+$", "names": ["scalar_divide"]},
            {"shape": r"^[A-Z][a-z]+ [a-z]+ %i [a-z]+ [a-z]+ [a-z]+ [a-z]+ %s$", "names": ["no_metatable"]},
        ],
        # (The two errors of a matrix's row writer: a row other than 1 to 4, and a row given a vector not of four
        # parts.)
        "matrix-errors": [
            {"shape": r"^[A-Z][a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ %i$", "names": ["no_field"]},
            {"shape": r"^[A-Z][a-z]+ [a-z]+ [a-z]+ 4D [a-z]+ %iD$", "names": ["row_size"]},
        ],
        "game-errors": [
            {"shape": r'^%s [a-z]+ [a-z]{2} [a-z]+ [a-z]{2} "[a-z]+" [a-z]{2} "[a-z]+"$', "names": ["difficulty"]},
            {"shape": r"^%s [a-z]+ [a-z]{3} [a-z]+ [a-z]+ %s$", "names": ["no_field"]},
        ],
    }),
})


# "phase_engine_script" (game 21): scenes, puzzles and the phone are scripts; a phase engine steps through the game's
# days and events; the interface is described by panel files, as in "arx_scripts". The screen is 640 by 480. Known
# game: nd21. (nd19 uses TitleCase engine scripts with Boot and SEQUENCER; nd20 holds FILTERAR_SC and runs on
# "filter_ar_script", as D02 does.)
#
# Its signature is PHASEENGINE_SC, which nd22 and later do not hold. BOOT_SC is required alongside it to avoid
# matching any game that holds a phase-engine script but no general boot.
ENGINES.append({
    "form": "phase_engine_script",
    "signature": {
        "archive": "CIF FILE HerInteractive",
        "scripts": ("BOOT_SC", "PHASEENGINE_SC"),
        "scripts_lacking": ("CONVOSYSTEM_SC",),
    },
    "records": {},
    "controls": {"keyboard": True},
    "library_texts_by_place": {"Ndui.dll": _READ_OUT_TEXTS},
    # (The conversations' texts as game 19's (see there); and the errors a physics world's CreateJoint raises when
    # its definition lacks a field it needs, the two lying together. And a joint's two errors (a field set; a joint
    # destroyed then used), the error of a field a type does not have, and its Game table's (a difficulty neither of
    # the two, a field it does not have, as the second Dossier game's).)
    "program_texts_by_place": dict(_convo_texts(False), **_type_texts("phase_engine_script"), **_DRAW_TEXTS, **_MAKER_TEXTS,
                                   figures=_POINT_RECT_ERRORS, **_MESSAGE_TEXTS, **_SCENE_CHANGE_TEXTS,
                                   **_CURSOR_TEXTS, **_SAVE_NAME_TEXTS, **{
        # (A number divided by a vector, a vector's + or - on a value that is not a vector, and a channel group given
        # to GetVolume.)
        "vector-errors": [
            {"shape": r"^[A-Z][a-z]+ [a-z]+ [a-z] [a-z]+ [a-z]+ [a-z] [a-z]+$", "names": ["scalar_divide"]},
            {"shape": r"^[A-Z][a-z]+ [a-z]+ %i [a-z]+ [a-z]+ [a-z]+ [a-z]+ %s$", "names": ["no_metatable"]},
        ],
        "sound-errors": [
            {"shape": r"^[A-Z][a-z]+ [a-z]+ [A-Z][a-z]+ [A-Z][a-z]+ [a-z]+ [A-Z][a-z]+[A-Z][a-z]+\.$",
             "names": ["group_volume"]},
        ],
        "physics-errors": [
            {"shape": r"^[A-Z][a-z]+AR:%s\{\} [a-z]+ [a-z]+ [a-z]+: %s$", "names": ["joint_needs_one_of"],
             "trail": ["joint_needs_field"]},
            {"shape": r"^[A-Z][a-z]+[A-Z][a-z]+:%s\(\) - [A-Z][a-z]+ [a-z]+ [a-z]+ [a-z] [A-Z][a-z]+[A-Z][a-z]+ [a-z]+ [a-z]+ "
                       r"[a-z]+ [a-z]+ [a-z]+ [a-z]+\.$", "names": ["joint_invalid"], "lead": ["joint_no_fields"]},
            # (The joint's registered type name, the first figure of its not-a-field error and the type its
            # DestroyJoint checks for: the second of the two texts of its shape, the shape's type name first.)
            {"shape": r"^[A-Z]{2}\.[A-Z][a-z]{6}[A-Z][a-z]{4}$", "names": [None, "joint_type"]},
        ],
        "field-errors": [
            {"shape": r"^%s [a-z]+ [a-z]{3} [a-z]+ [a-z]+ '%s'$", "names": ["no_field"]},
        ],
        "game-errors": [
            {"shape": r'^%s [a-z]+ [a-z]{2} [a-z]+ [a-z]{2} "[a-z]+" [a-z]{2} "[a-z]+"$', "names": ["difficulty"]},
            {"shape": r"^%s [a-z]+ [a-z]{3} [a-z]+ [a-z]+ %s$", "names": ["no_field"]},
        ],
        # (The error of a field its scene-graph node does not have, and the error of an achievement record made with
        # no id.)
        "graph-node-errors": [
            {"shape": r"^[A-Z][a-z]{4}[A-Z][a-z]{3} [a-z]+ [a-z]{3} [a-z]+ [a-z]+ %s$", "names": ["no_field"]},
        ],
        "achievement-errors": [
            {"shape": r"^[A-Z]{5}: [A-Z][a-z] [A-Z][a-z]+ [a-z]+ [a-z]+ [a-z]{2} [A-Z][a-z] [a-z]+$", "names": ["no_id"]},
        ],
    }),
})


# "filter_ar_script" (game D02): the second Dossier game; its boot, area and script structure differ from games 21 to
# 25 and 01R. It has BOOT_SC and FILTERAR_SC (a facial-recognition filter used throughout), but not CONVOSYSTEM_SC,
# AREAMANAGER_SC or PHASEENGINE_SC. FILTERAR_SC uniquely identifies it.
ENGINES.append({
    "form": "filter_ar_script",
    "signature": {
        "archive": "CIF FILE HerInteractive",
        "scripts": ("BOOT_SC", "FILTERAR_SC"),
        "scripts_lacking": ("CONVOSYSTEM_SC",),
    },
    "records": {},
    "controls": {"keyboard": True},
    "library_texts_by_place": {"Ndui.dll": _READ_OUT_TEXTS},
    # (The conversations' texts as game 19's (see there), for game 20; the second Dossier game's program holds
    # them in the same order. And, for the second Dossier game: the errors its vectors raise (a number divided by
    # a vector, Cross on vectors not of three parts), its quaternions' (an axis not of three parts, a field it does not
    # have, the helper's field error) and the type names of the two, its Game table's (a difficulty neither of the two,
    # a field it does not have), and the names of the scripts its program starts (the four it runs first, then the
    # typefaces'). Texts near a shaped one are found as for games 26 to 29 (see `_scripted_texts`).)
    "program_texts_by_place": dict(_convo_texts(True), **_type_texts("filter_ar_script"), **_DRAW_TEXTS, **_MAKER_TEXTS, **_MESSAGE_TEXTS, **_SCENE_CHANGE_TEXTS,
                                   **_CURSOR_TEXTS, **_SAVE_NAME_TEXTS, **{
        "vector-errors": [
            {"shape": r"^[A-Z][a-z]+ [a-z]+ [a-z] [a-z]+ [a-z]+ [a-z] [a-z]+$", "names": ["scalar_divide"],
             "near_after": [["cross_3d", r"^[A-Z][a-z]+ [a-z]+ [a-z]+ [a-z]{2} [0-9][A-Z]$"]]},
            # (A vector's + or - on a value that is not a vector, games 20 and D02.)
            {"shape": r"^[A-Z][a-z]+ [a-z]+ %i [a-z]+ [a-z]+ [a-z]+ [a-z]+ %s$", "names": ["no_metatable"]},
        ],
        # (A channel group given to GetVolume, games 20 and D02.)
        "sound-errors": [
            {"shape": r"^[A-Z][a-z]+ [a-z]+ [A-Z][a-z]+ [A-Z][a-z]+ [a-z]+ [A-Z][a-z]+[A-Z][a-z]+\.$",
             "names": ["group_volume"]},
        ],
        "quaternion-errors": [
            {"shape": r"^[A-Z][a-z]+ [a-z]+ [a-z]{2} [a-z] [0-9][A-Z] [a-z]+$", "names": ["axis_3d"]},
            {"shape": r"^[A-Z][a-z]+s [a-z]{2} [a-z]{3} [a-z]+ [a-z]+ %s$", "names": ["no_field"]},
            {"shape": r"^%s [a-z]+ [a-z]{3} [a-z]+ [a-z]+ '%s'$", "names": ["helper_no_field"]},
            # (The same error's forms for a number key and for any other key that is not a string, lying after it.)
            {"shape": r"^%s [a-z]+ [a-z]{3} [a-z]+ [a-z]+ %f$", "names": ["number_no_field"], "trail": ["key_no_field"]},
            {"shape": r"^[A-Z]{2}\.[A-Z][a-z]{9}[A-Z][a-z]{5}$", "names": ["helper_type"],
             "near_after": [["type", r"^[A-Z]{2}\.[A-Z][a-z]+$"]]},
        ],
        "game-errors": [
            {"shape": r'^%s [a-z]+ [a-z]{2} [a-z]+ [a-z]{2} "[a-z]+" [a-z]{2} "[a-z]+"$', "names": ["difficulty"]},
            {"shape": r"^%s [a-z]+ [a-z]{3} [a-z]+ [a-z]+ %s$", "names": ["no_field"]},
        ],
        # (Game 20's Ref: a mode neither of its two.)
        # (The second Dossier game's Rect:Print pattern; game 20's program has no Print and no such text.)
        "rect-texts": [
            {"shape": r"^\(%d,%d,%d,%d\) - %dx%d$", "names": ["print"]},
        ],
        "ref-errors": [
            {"shape": r"^[A-Z][a-z]+ [a-z]+ '%s' [a-z]{12}$", "names": ["mode"]},
        ],
        # (Game 20's achievement record made with no id, as game 21's; the second Dossier game's program has no
        # achievement record and no such text.)
        "achievement-errors": [
            {"shape": r"^[A-Z]{5}: [A-Z][a-z] [A-Z][a-z]+ [a-z]+ [a-z]+ [a-z]{2} [A-Z][a-z] [a-z]+$", "names": ["no_id"]},
        ],
        "startup-scripts": [
            {"shape": r"^[A-Z][a-z]+ [A-Z][a-z]+ [a-z]{2} [A-Z]+$", "names": [None],
             "near_after": [["flags", _X_SC], ["inventory", _X_SC], ["cursors", _X_SC], ["boot", _X_SC],
                            ["font", _X_SC]]},
        ],
    }),
})


# "area_manager_script" (games 22 on): scenes, puzzles, conversations and the phone are all scripts; the interface is
# still described by panel files, as in "arx_scripts". The screen is 640 by 480. nd22 is the earliest game known to run
# on it.
# There is no engine 23: the engine refuses a package that names it, and such a package must be made again.
#
# Its signature is the set that games nd22, nd01r, nd23, nd24 and nd25 all hold: the boot, conversation and area
# scripts. Of the other games, nd19, nd20, nd21 lack the conversation script (they run on the forms above), nd27 on
# lack the boot script. nd26 holds all three but is not on this engine (it builds its interface as nd27 on do):
# a script only it holds (the text table's start-up, AUTOTEXTBOOT_SC) keeps it from being taken for it. (The
# enumerations script is not part of the set: nd24 lacks it.)
ENGINES.append({
    "form": "area_manager_script",
    "signature": {
        "archive": "CIF FILE HerInteractive",
        "scripts": ("BOOT_SC", "CONVOSYSTEM_SC", "AREAMANAGER_SC"),
        "scripts_lacking": ("AUTOTEXTBOOT_SC",),
    },
    "records": {},
    "controls": {"keyboard": True},
    "library_texts_by_place": _PANEL_TEXTS,
    # Text of the program's own, found by place as for "arx_scripts" (see there): the figures' first line (the piece
    # after a turning scene's name, with the pieces lying beside it as D01's do), and the error a sound channel group
    # given to GetVolume raises; and the error a player made without one of its two scenes raises (game 22's program
    # raises the one text, naming the first scene, for either missing).
    "program_texts_by_place": {
        **_MESSAGE_TEXTS, **_SCENE_CHANGE_TEXTS, **_CURSOR_TEXTS, **_SAVE_NAME_TEXTS,
        "figures": _POINT_RECT_ERRORS,
        "player-errors": [
            {"shape": r"^[A-Z][a-z]+ '[a-z]{6}[A-Z][a-z][A-Z][a-z]{4}' [a-z]+ [a-z]+ [a-z]+$", "names": ["missing_scene"]},
        ],
        # (The scenes' managers and the cheat dialog's Managers tab: the template its lines are made from (just after
        # the tab's name); a name taken twice, a manager that stops, one answering no text and the place that error
        # names; adding from no scene, and a manager not a function; the words between a manager's name and its text,
        # which lie just after the error of a Lua state mapped to the wrong scene; the mark between a scene's name and
        # a manager's, which lies just before the error of a CIF file's unreadable header.)
        "manager-texts": [
            {"after": "CheatManagerTab", "names": ["template"]},
            {"shape": r"^[A-Z][a-z]{6} [a-z]{4} %s [a-z]{7} [a-z]{5}$", "names": ["taken"],
             "trail": ["stringize_error", "not_string", "not_string_title"]},
            {"shape": r"^[A-Z][a-z]+ [a-z]{2} [a-z]{3} [a-z] [a-z]+ [a-z]{4} [a-z] [a-z]+-[a-z]+ [A-Z][a-z]{2} [a-z]+$",
             "names": ["non_scene"], "trail": ["not_function"]},
            {"shape": r"^[A-Z][a-z]+ [A-Z][a-z]{2} [a-z]{5} [a-z]{6} [a-z]{2} [a-z]{5} [A-Z][a-z]+::[A-Z][a-z]+$",
             "names": [None], "trail": ["equals"]},
            {"shape": r"^[A-Z][a-z]+ [a-z]{2} [a-z]{4} [A-Z][a-z]{2} [a-z]{4} [a-z]+ - [a-z]{4} %s$", "names": [None],
             "lead": ["join"]},
        ],
        "sound-errors": [
            {"shape": r"^[A-Z][a-z]+ [a-z]+ [A-Z][a-z]+ [A-Z][a-z]+ [a-z]+ [A-Z][a-z]+[A-Z][a-z]+\.$",
             "names": ["group_volume"]},
            # (A channel group given to IsPlaying, game 22 only; the programs of 23, 24, 25 and 01R have no
            # IsPlaying.)
            {"shape": r"^[A-Z][a-z]+ [a-z]+ [A-Z][a-z]+ [A-Z][a-z]+ [a-z]+ [A-Z][a-z]+[A-Z][a-z]+$",
             "names": ["group_is_playing"], "may_lack": True},
        ],
        # (The error a vector's + or - raises on a value that is not a vector, and the vector's type name it gives,
        # which lies just after its helper's (the helper's shape told apart from the matrix helper's by its fifth
        # letter).)
        "vector-errors": [
            {"shape": r"^[A-Z][a-z]+ [a-z]+ %i [a-z]+ [a-z]+ [a-z]+ [a-z]+ %s$", "names": ["no_metatable"]},
            {"shape": r"^[A-Z]{2}\.[A-Z][a-z]{3}[n-z][a-z][A-Z][a-z]{5}$", "names": [None],
             "near_after": [["vector_type", r"^[A-Z]{2}\.[A-Z][a-z]+$"]]},
        ],
        # (Game 22's particle record: a stage name that matches no stage, and a stage without a string name (the
        # field's error's lead and its words after the field). Games 23, 24, 25 and 01R's programs hold neither, and
        # their packages note it.)
        "particle-errors": [
            {"shape": r"^[A-Z][a-z]+ [a-z]+ '%s' [a-z]+ [a-z]+ [a-z]+ [a-z] [a-z]+ [a-z]+$", "names": ["unknown_stage"]},
            {"shape": r"^[A-Z][a-z]+ [A-Z]{2} [a-z]+ [a-z]+ '$", "names": ["field_lead"],
             "near_after": [["stage_string", r"^ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z] [a-z]+ [a-z]+ [a-z]+ [a-z]+$"]]},
        ],
        **_type_texts("area_manager_script"),
        **_DRAW_TEXTS,
        **_MAKER_TEXTS,
    },
})

# Text of the program's own for the fully scripted games (26 to 32), found by place as for "arx_scripts" (see there),
# the texts near a shaped one each by a shape of its own (program_texts.find_texts_by_place, "near_before" and
# "near_after"): the streams' errors, their places' names, the save keys, the system streams' names and scenes; the
# streams' log lines; the hub's unique alias; the records' errors; the start-up and include scripts' names; the brain's
# names and errors (game 27's brain has its own two); the flags' error; the Message global; the font loader's names and
# errors. Games 26 to 29's programs and the later ones (games 30 to 32) lay the system streams out
# differently. The brain's texts are in games 27 to 32's programs, game 27's own brain errors in 27's alone, Message
# in 28 to 32's.


_LOADSAVE_WHERE = r"^[A-Z][A-Z][a-z]{3}[A-Z][a-z]{3}::[A-Z][a-z]{3}[A-Z][a-z]{3}$"


def _scripted_texts(mixed_case_streams):
    if mixed_case_streams:
        system = [["load_where", r"^[A-Z][a-z]+::[A-Za-z]+_[A-Z][a-z]+$"],
                  ["manager_scene", r"^[A-Z][a-z]+_[A-Z][a-z]+_[A-Z]{2}$"], ["manager_mixed", r"^[A-Z][a-z]+$"],
                  ["cheat_scene", r"^[A-Z][a-z]+_[A-Z][a-z]+_[A-Z]{2}$"], ["cheat_mixed", r"^[A-Z][a-z]+$"],
                  ["main_scene", r"^[a-z][0-9]$"], ["ui_scene", r"^[A-Z]{2}_[A-Z][a-z]+_[A-Z]{2}$"],
                  ["sidecar_scene", r"^[A-Z][a-z]+_[A-Z][a-z]+_[A-Z]{2}$"]]
    else:
        system = [["load_where", r"^[A-Z][a-z]+::[A-Za-z]+_[A-Z][a-z]+$"],
                  ["manager", r"^[A-Z]+$"], ["manager_scene", r"^[A-Z]+_[A-Z]+_[A-Z]{2}$"],
                  ["cheat", r"^[A-Z]+$"], ["cheat_scene", r"^[A-Z]+_[A-Z]+_[A-Z]{2}$"],
                  ["main_scene", r"^[A-Z][0-9]$"], ["ui_scene", r"^[A-Z]{2}_[A-Z]+_[A-Z]{2}$"]]
    streams = [
        {"shape": r"^[A-Z][a-z]+ [a-z]+ [a-z]+ %s [a-z]+ [a-z]+ [a-z]+ [a-z]+$", "names": ["start_error"],
         "near_before": [["save_key", _XY]], "near_after": [["start_where", _PLACE]]},
        {"shape": r"^[A-Z][a-z]+ [a-z]{3} [a-z]+ %s$", "names": ["end_error"],
         # (The places' stream lies just after.)
         # (The game's node and the viewport's lie just before the interface's, the streams' parents.)
         "near_before": [["game_node", r"^[A-Z]{4}$"], ["vp_node", r"^[A-Z]{2}$"], ["ui", r"^[A-Z]{2}$"]],
         "near_after": [["end_where", _PLACE], ["env", r"^[A-Z]{3}$"]]},
        {"shape": r"^[a-z]+<%s>$", "names": ["stream_key"]},
        {"shape": r"^[A-Z][a-z]+ [a-z]{2} [a-z]{2} [a-z]+ [a-z]+ [a-z]{2} %s$", "names": ["no_save_data"],
         "near_after": system},
        {"shape": r"^[A-Z][a-z]+ [a-z]+ [a-z]+ '[a-z]{5}' [a-z]+$", "names": ["no_scene_field"],
         "near_after": [["manager", r"^[A-Z]+$"], ["cheat", r"^[A-Z]+$"]] if mixed_case_streams else []},
        {"shape": r"^%s [a-z]{2} [a-z]+ [a-z]+$", "names": [None],
         "near_before": [["main", r"^[A-Z]+$"], [None, _X_SC], [None, r"^[A-Z][a-z]+$"]]},
    ]
    if mixed_case_streams:
        streams.append({"shape": r"^%s%s %s$", "names": [None],
                        "near_after": [[None, r"^_[A-Z]+$"], ["sidecar", r"^[A-Z][a-z]+$"],
                                       [None, r"^[A-Z][a-z]+\.[a-z]+$"]]})
    return {
        "streams": streams,
        # (The error a key name the Key table lacks raises.)
        "key-errors": [
            {"shape": r"^[A-Z][a-z]{4} '%s' [a-z]{2} [A-Z][a-z]{2} [a-z]{5} [a-z]{4} [a-z]{3} [a-z]{5}$",
             "names": ["missing"]},
        ],
        # (A change of scene for a stream that is not running: the log line naming the stream and the scene, and the
        # place it is written under, which lies just after.)
        "scene-change": [
            {"shape": r"^[A-Z][a-z]{5} [a-z]{6} [a-z]{6} %s [a-z]{2} [a-z]{5} %s [a-z]{7} [a-z]{3} [a-z]{6} [a-z]{2} [a-z]{3} "
                      r"[a-z]{6}$", "names": ["not_active"],
             "near_after": [["not_active_where", r"^[A-Z][a-z]{4}[A-Z][a-z]{6}::[A-Z][a-z]{5}$"]]},
            # (A change refused while the stream is already changing: the log line, games 26 to 32.)
            {"shape": r"^[A-Z][a-z]{5} [a-z]{6} [a-z]{6} '%s' [a-z]{2} [a-z]{5} '%s' [a-z]{7} [a-z]{2}'[a-z] [a-z]{7} "
                      r"[a-z]{8} [a-z]{2} '%s'$", "names": ["already_changing"], "may_lack": True},
            # (A change refused while the stream is being begun: the log line, game 29.)
            {"shape": r"^[A-Z][a-z]{5} [a-z]{6} [a-z]{6} '%s' [a-z]{7} [a-z]{2}'[a-z] [a-z]{12}$",
             "names": ["initializing"], "may_lack": True},
            # (A stream's change made at once from a scene that only passes it on, and the error line for too many in a
            # row, with the place both are written under, which lies just before: games 26 to 32.)
            {"shape": r"^[A-Z][a-z]{2} [a-z]{4} [a-z]{12} [a-z]{6} [a-z]{2} [a-z] [a-z]{3}\. [A-Z][a-z]{7} [a-z]{5} [a-z]{6} "
                      r"[a-z]{4} [a-z]{9}$", "names": ["housekeeping_loop"], "may_lack": True,
             "near_before": [["maintenance_where", r"^[A-Z][a-z]{5}::[A-Z][a-z]{10}$"]]},
            {"shape": r"^[A-Z][a-z]{5} [a-z]{10} [a-z]{9} [a-z]{6} [a-z]{4} [a-z]{12} [a-z]{5} %s [a-z]{2} %s$",
             "names": ["housekeeping"], "may_lack": True},
        ],
        # (A text's byte neither a word's nor whitespace: an error line, and its caption.)
        "text-errors": [
            {"shape": r"^[A-Z][a-z]+ [a-z]+ %i [a-z]+ [a-z]+ [a-z]+ [a-z] [a-z]+ [a-z]+ [a-z]+$", "names": ["delimiter"],
             "near_after": [["delimiter_where", r"^[A-Z][a-z]+[A-Z][a-z]+::[A-Z][a-z]+[A-Z][a-z]+$"]]},
        ],
        # (What a Text shows for an autotext key its table lacks, the key filled in.)
        "text": [
            {"shape": r"^[A-Z][a-z]{7} [a-z]{5} '%s' [a-z]{4} [a-z]{3} [a-z]{5}$", "names": ["autotext_missing"]},
            # (What Autotext:SafeGet gives for a key its table lacks, the key filled in; games 31 and 32.)
            {"shape": r"^[A-Z][a-z]{6} [a-z]{8}: '%s'$", "names": ["safe_get_missing"], "may_lack": True},
        ],
        # (The Lua library's word for an argument not given, games 28 to 32 four texts before
        # its argument error's form; games 26 and 27 lay it out among the base library's names, three texts after the
        # chunk name's form, "@" and a string. Each program fits one of the two rules.)
        "lua-errors": [
            {"shape": r"^[a-z]{3} [a-z]{8} #%d [a-z]{2} '%s' \(%s\)$", "names": [None],
             "near_before": [["no_value", r"^[a-z]{2} [a-z]{5}$"]]},
            {"shape": r"^@%s$", "names": [None], "near_after": [["no_value", r"^[a-z]{2} [a-z]{5}$"]], "gap": 3},
        ],
        "stream-log": [
            {"shape": r"^%s [a-z]+ [a-z]+ %s [a-z]+ [a-z]+$",
             "names": ["enable", "disable", "play", "pause", "lock", "unlock"]},
        ],
        "hub": [
            # (A child named by its parent's counter, the form lying just before.)
            {"shape": r"^[A-Z][a-z]+%06i$", "names": ["unique_alias"], "near_before": [["child_name", r"^%06i$"]],
             # (The key focus's two messages lie just after the alias place.)
             "near_after": [["register_where", r"^[A-Z][a-z]+::[A-Z][a-z]+[A-Z][a-z]+[A-Z][a-z]+$"], [None, r"^%s/%s$"],
                            ["gain_key_focus", r"^[A-Z][a-z]{3}[A-Z][a-z]{2}[A-Z][a-z]{4}$"],
                            ["lose_key_focus", r"^[A-Z][a-z]{3}[A-Z][a-z]{2}[A-Z][a-z]{4}$"],
                            # (The scene graph's root node, the key-focus messages' sender, its name the first
                            # of every record's path.)
                            ["root_node", r"^[A-Z][a-z]{2}$"]]},
        ],
        "record-errors": [
            {"shape": r"^[A-Z][a-z]+ [a-z]+ [a-z]+ '[A-Z][a-z]+' [a-z]+ [A-Z]{2}: %s$", "names": ["receive_override"]},
            # (A record's script stopped: an error line.)
            {"shape": r"^[A-Z][a-z]+ [a-z]+ [a-z]+ '%s': %s$", "names": ["run_override"]},
            {"shape": r"^[A-Z]{2} [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+$", "names": [None],
             "near_after": [[name, _SLAVE] for name in ("slave_clean", "slave_send", "slave_try_send",
                                                        "slave_send_as_alias", "slave_try_send_as_alias",
                                                        "slave_register_alias", "slave_deregister_alias")]},
            # (A slave record's Detach (games 30 to 32 only) and the six fields it refuses to be set.)
            {"shape": r"^[A-Z][a-z]+ [a-z]{3} [a-z]{5} '[A-Z][a-z]{5}' [a-z]{2} [a-z] [a-z]{5} [A-Z]{2}$",
             "names": ["slave_detach"]},
            {"shape": r"^[A-Z][a-z]+ [a-z]{3} [a-z]+(?:[A-Z][a-z]*)? [a-z]{5} [a-z]{2} [a-z] [a-z]{5} [A-Z]{2}$",
             "names": ["slave_set_local_enabled", "slave_set_local_visible", "slave_set_local_paused", "slave_set_z",
                       "slave_set_key_z", "slave_set_active"]},
        ],
        "startup-scripts": [
            {"shape": r'^[A-Z][a-z]+ "%s" [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+$', "names": [None],
             "near_before": [["autotext_boot", _XY_SC]]},
            {"shape": r"^%s [a-z]{2} [a-z]+ [a-z]+$", "names": [None], "near_before": [["cursors", _X_SC]]},
            {"shape": r"^[A-Z][a-z]{2} %s [a-z]{2} [a-z]+ [a-z]+$", "names": [None],
             "near_before": [["envs", _X_SC], [None, r"^[A-Z][a-z]+$"]],
             "near_after": [[None, r"^[A-Z][a-z]+$"], ["flags", _X_SC]]},
            {"shape": r"^[A-Z][a-z]+ [a-z]+ '%s' [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+$", "names": [None],
             "near_after": [["build_number", _XY_SC]]},
            {"shape": r"^[A-Z][a-z]{3} %s [a-z]{2} [a-z]{7} [a-z]{5}$", "names": [None],
             "near_before": [["inventory_init", _XY_SC]]},
            {"shape": r"^%s%s %s$", "names": [None],
             "near_after": [[None, r"^_[A-Z]+$"], [None, r"^[A-Z][a-z]+\.[a-z]+$"], [None, r"^[a-z]+[A-Z][a-z]+$"],
                            [None, r"^[A-Z][a-z]+$"], ["strs", _X_SC], ["vars", _X_SC]]},
            {"shape": r"^[A-Z][a-z]+ [a-z]+ [a-z]{2} [a-z]+ '%s'$", "names": [None],
             "near_after": [["math", r"^[A-Za-z]+_[A-Z]{2}$"], ["fader", r"^[A-Za-z]+_[A-Z]{2}$"],
                            ["string", r"^[A-Za-z]+_[A-Z]{2}$"], ["shortcuts", r"^[A-Za-z]+_[A-Z]{2}$"]]},
            {"shape": r"^[A-Z][a-z]+::[A-Z][a-z]+::[A-Z][a-z]+[A-Z][a-z]+$", "names": ["load_where"]},
        ],
        "brain": [
            {"shape": r"^[A-Z][a-z]+ [a-z]+ %s [a-z]+: %s$", "names": ["function_failed"],
             "near_before": [["save_key", r"^[A-Z][a-z]+s$"], ["script", _X_SC], ["global", r"^[A-Z][a-z]+$"]]},
            {"shape": r"^[A-Z][a-z]+ %s [a-z]{2} [a-z]{3} [a-z]{8}$", "names": ["not_writable"],
             "near_before": [["init_global", r"^[A-Z][a-z]{4}[A-Z][a-z]{3}$"],
                             ["no_flag_named", r"^[A-Z][a-z]+ [a-z]{2} [a-z]{2} [a-z]{4} [a-z]{5} %s$"]],
             "near_after": [["writable", r"^[A-Z][a-z]+ %s [a-z]{2} [a-z]+$"],
                            ["not_cached", r"^[A-Z][a-z]+ %s [a-z]{2} [a-z]{3} [a-z]+$"]]},
            {"shape": r"^[A-Z][a-z]+ [a-z]+ [a-z]+ %i [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+$", "names": ["few_fields"],
             "near_before": [["init_global", r"^[A-Z][a-z]{4}[A-Z][a-z]{3}$"]],
             "near_after": [["no_function", r"^[A-Z][a-z]+ [a-z]+ [a-z]+ %i [a-z]+ [a-z]+ [a-z]+ [a-z]+$"]]},
            # (Game 27's brain read by any key that is neither a name nor one of its four methods; game 27 alone.)
            {"shape": r"^[A-Z][a-z]{4} [a-z]{2} [a-z]{2} [a-z]{5} [a-z]{3} %s$", "names": ["no_logic"]},
        ],
        "flags": [
            {"shape": r"^[A-Z][a-z]+ [a-z]{2} [a-z]{2} [a-z]+ %s$", "names": ["no_flag"]},
        ],
        "message": [
            {"shape": r"^[A-Z][a-z]+ [a-z]{4} [a-z]{3} [a-z]+ [a-z]+ [a-z]{2} [a-z]+ %s$", "names": [None],
             "near_after": [["global", r"^[A-Z][a-z]+$"], [None, r"^[A-Z][a-z]+[A-Z][a-z]+[A-Z][a-z]+$"]]},
        ],
        # (Game's saving, loading and leaving calls. ShowLink's missing
        # autotext, then Save's, IsContinue's and Load's table and name errors, the autotext and invalid-name errors;
        # the load's missing-file line, its place and the save's ending; the field type error (27 to 32); Lua's own
        # argument errors; the name rule's characters and, 27 to 32, the 22 device names (game 26's program has none).)
        "game-save": [
            {"shape": r"^[A-Z][a-z]{7} '%s' [a-z]{3} [a-z]{5}$", "names": ["link_autotext"],
             "near_after": [[None, r"^[a-z]{4}$"],
                            ["save_table", r"^[A-Z][a-z]+:[A-Za-z]+ [a-z]+ [a-z] [a-z]+ [a-z]{2} [a-z] [a-z]+$"],
                            ["save_name", r"^[A-Z][a-z]+:[A-Za-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z] '[a-z]+' [a-z]+$"],
                            ["autotext_ref", r"^[A-Z][a-z]{3} [a-z]{4} [a-z]+ [a-z]+ '%s' [a-z]+ [a-z]+ [a-z]+$"],
                            ["invalid_name", r"^[A-Z][a-z]{3} [a-z]{4} [a-z]{4} [a-z]{4} '%s' [a-z]{2} [a-z]{2} [a-z]+ [a-z]+$"],
                            ["is_continue_table", r"^[A-Z][a-z]+:[A-Za-z]+ [a-z]+ [a-z] [a-z]+ [a-z]{2} [a-z] [a-z]+$"],
                            ["is_continue_name", r"^[A-Z][a-z]+:[A-Za-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z] '[a-z]+' [a-z]+$"],
                            ["load_table", r"^[A-Z][a-z]+:[A-Za-z]+ [a-z]+ [a-z] [a-z]+ [a-z]{2} [a-z] [a-z]+$"],
                            ["load_name", r"^[A-Z][a-z]+:[A-Za-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z] '[a-z]+' [a-z]+$"]]},
            {"shape": r"^[A-Z][a-z]+ [a-z]{4} '%s' [a-z]+ [a-z]{3} [a-z]{4} [a-z]{4} [a-z]{3} [a-z]+$", "names": ["load_missing"],
             "near_before": [["save_ending", r"^\.[A-Z][a-z][A-Z][a-z]{2}[A-Z][a-z]{3}$"]],
             "near_after": [["load_where", r"^[A-Z][a-z]+::[A-Z][a-z]+$"]]},
            {"shape": r"^[A-Z][a-z]{2} [a-z]{3} [a-z]{3} [a-z]{8} [a-z]{4} [a-z]{4} [a-z] [a-z]{5}$", "names": ["field_type"]},
            # (The message and caption with which the program ends when a save cannot be written, and when a save cannot
            # be read (its file's and its header's captions).)
            {"shape": r"^[A-Z][a-z]{4} [a-z]{4} [a-z]{2} [a-z]{9}$", "names": ["load_corrupt"],
             "near_before": [["save_failed", r"^[A-Z][a-z]{4} [a-z]{3} [a-z]{4} [a-z]{4}$"],
                             ["save_where", _LOADSAVE_WHERE], [None, _LOADSAVE_WHERE]],
             "near_after": [["load_file_where", _LOADSAVE_WHERE], ["load_meta_where", _LOADSAVE_WHERE]]},
            {"shape": r"^[a-z]{3} [a-z]{8} #%d [a-z]{2} '%s' \(%s\)$", "names": ["lua_bad_argument"],
             "near_after": [["lua_expected", r"^%s [a-z]{8}, [a-z]{3} %s$"]]},
            {"shape": r'^[<>:*?"/\\|]{9}$', "names": ["bad_characters"]},
            {"shape": r'^[<>:*?"/\\|]{9}$', "names": [None],
             "near_before": [["device_%d" % i, r"^[A-Z]{3}$" if i <= 4 else r"^[A-Z]{3}[1-9]$"] for i in range(1, 23)]},
        ],
        # (The picture loader's error and its two named trees.)
        "trees": [
            {"shape": r"^[A-Z][a-z]+ [a-z]+ - [a-z]+ [a-z]{3} [a-z]+ [a-z]+ %s [a-z]+ [a-z]+ %s$", "names": ["extract_error"],
             "near_after": [["save_file", r"^[A-Z][a-z]{3}[A-Z][a-z]{3}$"], ["load_save", r"^[A-Z][a-z]{3}[A-Z][a-z]{3}$"]]},
            # (The tree a picture is looked for in when none is given; games 26 to 31 beside
            # the touch file's path, game 32 beside the message box's caption.)
            {"shape": r"^\.\.\\[A-Z][a-z]{3}\\[a-z]+$", "names": [None],
             "near_before": [["default_tree", r"^[A-Z]{7}$"], [None, r"^\.[a-z]{3}$"]]},
            {"shape": r"^[A-Z][a-z]{6} [a-z]{2} [A-Z][a-z]{4}$", "names": [None], "gap": 0,
             "near_before": [["default_tree", r"^[A-Z]{7}$"], [None, r"^[A-Z][a-z]{5}: $"]]},
        ],
        # (A second InitIDs' error, games 28 to 32.)
        "achievements": [
            {"shape": r"^[A-Z][a-z]{11} [a-z]{3} [a-z]{7} [a-z]{6}$", "names": ["already_loaded"]},
        ],
        "font-errors": [
            {"shape": r"^[A-Z][a-z]+ [a-z]+ [a-z]+ %i [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ \[%i, %i\]$",
             "names": ["color_range"], "near_before": [["script", _X_SC], ["boot_global", _XY]],
             "near_after": [["load_where", r"^[A-Z][a-z]+::[A-Z][a-z]+$"]]},
            {"shape": r"^[A-Z][a-z]+ [a-z]+ %i [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+$", "names": ["number_twice"]},
            {"shape": r"^[A-Z][a-z]+ [a-z]+ %i [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ \[%i, %i\]$", "names": ["number_range"]},
            {"shape": r"^[A-Z][a-z]+ [a-z]+ %s [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+$", "names": ["name_twice"]},
            {"shape": r"^[A-Z][a-z]+ [a-z]+ [a-z]{6} %i [a-z]+ [a-z]+ [a-z]+$", "names": ["default_number"]},
            {"shape": r"^[A-Z][a-z]+ [a-z]+ [a-z]{5} %i [a-z]+ [a-z]+ [a-z]+$", "names": ["default_color"],
             "near_after": [["init_global", _XY]]},
            {"shape": r"^[A-Z][a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+, [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+$",
             "names": ["fields_missing"], "near_after": [["colors_init", r"^[A-Z][a-z]+[A-Z][a-z]+[A-Z][a-z]+$"]]},
            {"shape": r"^[A-Z][a-z]+ %s [a-z]+ [a-z]+ '%s' [a-z]+$", "names": ["no_face"]},
            {"shape": r"^[A-Z][a-z]+ %s, %s [a-z]+ [a-z]+ '[a-z]+' [a-z]+$", "names": ["no_ovl", "no_height", "no_kerning"]},
            {"shape": r"^[A-Z][a-z]+ %s, %s, [a-z]+ '%c' [a-z ',]+$", "names": ["letter_fields"]},
            {"shape": r"^[A-Z][a-z]+ %s, %s, [a-z]+ [a-z]+ %i [a-z ',]+$", "names": ["kern_fields"]},
        ],
    }


# The records' own texts in the same engines: the errors of a record's fields that
# cannot be set (games 26 to 32) and of the stages (26 to 28: a repeated or unknown stage name, localTransform set while
# stages exist, sinLerp read or set); the making table's error; the slider's and the button's errors and the slider's
# log place; the sink's default pointer; the inventory's error; the three sound groups' names (26 to 28 just before the
# group calls' names, 29 to 32 just after the missing-file error: the second rule then places them over the first,
# which fits other texts there); the animator's errors (29 to 32; game 32 has a fifth, polar, track).
_SET_AR = r"^[A-Z][a-z]+ [a-z]{3} [a-z]+(?:[A-Z][a-z]+)? [a-z]+ [a-z]{2} [a-z]{2} [A-Z]{2}$"
_HS_FIELD = r"^[A-Z][a-z]+ [A-Z]{2} [a-z]+ [a-z]+ [a-z]{2} '[a-z]{2}' [a-z]+$"
_SET_SLIDER = r"^[A-Z][a-z]+ [a-z]{3} [a-z]+ '[a-z]+(?:[A-Z][a-z]+)?' [a-z]{2} [a-z] [a-z]+ [A-Z]{2}$"
_UPPER = r"^[A-Z]+$"
# (The interface kinds' texts. A hotspot's pointer and size logs, its tooltip
# manager's default name and the tooltip's two messages (26 to 28 beside that name; 29 to 32 the same two texts kept
# once, beside the films' calls), its fields that cannot be set (29 to 32 one more, cursorTile) and, 29 to 32, the name
# of its tile's call; the button's isLeft (29 to 32); the check box's, radio button's and edit box's making errors and
# fields that cannot be set, the radio button's message to its group, the edit box's two forms; the override's circle
# error; the overlay combiner's (29 to 32) and the integer grid's (30 to 32) errors and logs; the inventory's force
# logs and its two equip points (29 to 32); the ending of Game.exeName (29 to 32).)
_SET_HOTSPOT = r"^[A-Z][a-z]+ [a-z]{3} '(?:[a-z]{4}|[a-z]{5}[A-Z][a-z]{3}|[A-Z][a-z]{4}(?:[A-Z][a-z]{7})?|[A-Z][a-z]{6})' [a-z]+ [a-z]{2} [a-z] [a-z]{7}$"
_SET_BOX = r"^[A-Z][a-z]+ [a-z]{3} [a-z]+ '[A-Za-z]+' [a-z]{2} [a-z] [a-z]{5} [a-z]{3} [A-Z]{2}$"
_SET_RADIO = r"^[A-Z][a-z]+ [a-z]{3} [a-z]+ '[A-Za-z]+' [a-z]{2} [a-z] [a-z]{5} [a-z]{6} [A-Z]{2}$"
_SET_EDIT = r"^[A-Z][a-z]+ [a-z]{3} [a-z]+ '[A-Za-z]+' [a-z]{2} [a-z]{2} [a-z]{4} [a-z]{3}$"
_SET_GRID = r"^[A-Z][a-z]+ [a-z]{3} [a-z]+ '[A-Za-z]+' [a-z]{2} [a-z]{2} [A-Z][a-z]{2}[A-Z][a-z]{3} [A-Z]{2}$"
_CAP4 = r"^[A-Z][a-z]{3}$"
_SET_OVERLAY = r"^[A-Z][a-z]+ [a-z]{3} [a-z]+ '%s' [a-z]{2} [a-z]{2} [a-z]+ [A-Z]{2}$"
_BOX_FIELDS = ["set_hs", "set_up_ovl", "set_base_ovl", "set_down_ovl", "set_over_ovl", "set_selected_ovl", "set_text"]


def _interface_texts():
    return {
        # (The error writer's box, shown only with the hidden DebugOutput setting: its caption, the two line marks and
        # the form each line is written in (mark, caption, text).)
        "error-box": [
            {"shape": r"^[A-Z][a-z]{6} [a-z]{2} [A-Z][a-z]{4}$", "names": ["caption"]},
            {"shape": r"^%s%s %s$", "names": ["line"],
             "near_before": [["error", r"^[A-Z][a-z]{4}:$"], ["warning", r"^[A-Z][a-z]{6}:$"]]},
        ],
        "hotspot": [
            # (The four pointer states' names the log's first blank takes lie just before
            # it, as the cursor pass meets them: over and not held, a drag over it, held and over, held and not over.)
            {"shape": r"^%s [a-z]+ [a-z]{3} [a-z]{2} '%s' [a-z]{3} [a-z]{4} [a-z]{4} [a-z]{3} [a-z]{5}$",
             "names": ["cursor_missing"],
             "near_before": [["tooltip_manager", r"^[A-Z][a-z]{6}$"],
                             ["state_start", r"^[a-z]{4}[A-Z][a-z]{2}[A-Z][a-z]{6}[A-Z][a-z]{2}[A-Z][a-z]{3}$"],
                             ["state_drag_on", r"^[a-z]{4}[A-Z][a-z]{2}[A-Z][a-z]{6}[A-Z][a-z]{3}$"],
                             ["state_down", r"^[a-z]{4}[A-Z][a-z]{6}$"],
                             ["state_drag_off", r"^[a-z]{3}[A-Z][a-z]{3}[A-Z][a-z]{6}$"]],
             "near_after": [["ref_size", r"^[A-Z][a-z]+ %s [a-z]{3} [a-z]{4} %s [a-z]{3} [a-z]{3} [a-z]{3} [a-z]{4} [a-z]{4}$"],
                            # (The ref_size line's caption.)
                            ["ref_size_where", r"^[A-Z][a-z]+[A-Z][a-z]+::[A-Z][a-z]+[A-Z][a-z]+$"]]},
            {"shape": r"^[a-z]{4}[A-Z][a-z]{2}[A-Z][a-z]{6}[A-Z][a-z]{2}[A-Z][a-z]{3}$", "names": [None], "gap": 0,
             "near_before": [["show", _CAP4], ["hide", _CAP4]]},
            {"shape": r"^[A-Z][a-z]{4} [A-Z]{2} [a-z]+ [a-z]{2} [a-z]+ [a-z]+ [a-z] '[a-z]{5}' [a-z]+$", "names": [None],
             "near_before": [["show", _CAP4], ["hide", _CAP4], [None, r"^[A-Z][a-z]{9}[A-Z][a-z]{4}$"]]},
            {"shape": _SET_HOTSPOT, "names": ["set_mouse_over", "set_down", "set_done", "set_reset", "set_reset_inactive",
                                              "set_restart"]},
            {"shape": r"^[A-Z][a-z]+ [a-z]{3} '[a-z]{6}[A-Z][a-z]{3}' [a-z]+ [a-z]{2} [a-z] [a-z]{7}$", "names": ["set_cursor_tile"]},
            # (Game 32's AddKey and RemoveKey cannot be set.)
            {"shape": r"^[A-Z][a-z]+ [a-z]{3} '[A-Z][a-z]{2}[A-Z][a-z]{2}' [a-z]+ [a-z]{2} [a-z] [a-z]{7}$", "names": ["set_add_key"]},
            {"shape": r"^[A-Z][a-z]+ [a-z]{3} '[A-Z][a-z]{5}[A-Z][a-z]{2}' [a-z]+ [a-z]{2} [a-z] [a-z]{7}$", "names": ["set_remove_key"]},
            {"shape": r"^[A-Z][a-z]+ [a-z]{3} '[A-Z][a-z]{6}' [a-z]+ [a-z]{2} [a-z] [a-z]{7}$", "names": [None], "gap": 0,
             "near_after": [["tile_changed", r"^[A-Z][a-z][A-Z][a-z]{3}[A-Z][a-z]{6}$"]]},
        ],
        "checkbox": [
            {"shape": r"^[A-Z][a-z]{4}[A-Z][a-z]{2} [A-Z]{2} [a-z]+ [a-z]+ [a-z]{2} '[a-z]{2}' [a-z]+$", "names": ["no_hs"],
             "near_after": [[name, _SET_BOX] for name in _BOX_FIELDS]},
        ],
        "radio": [
            {"shape": r"^[A-Z][a-z]{4}[A-Z][a-z]{5} [A-Z]{2} [a-z]+ [a-z]+ [a-z]{2} '[a-z]{2}' [a-z]+$", "names": ["no_hs"],
             "near_after": [["no_group", r"^[A-Z][a-z]{4}[A-Z][a-z]{5} [A-Z]{2} [a-z]+ [a-z]+ [a-z] '[a-z]+[A-Z][a-z]+' [a-z]+$"]]
                           + [[name, _SET_RADIO] for name in _BOX_FIELDS]
                           + [["deselect", r"^[A-Z][a-z]+$"]]},
            {"shape": r"^[A-Z][a-z]+ [a-z]{3} [a-z]+ '[a-z]{5}[A-Z][a-z]{3}' [a-z]{2} [a-z] [a-z]{5} [a-z]{6} [A-Z]{2}$",
             "names": ["set_group_name"]},
        ],
        "editbox": [
            {"shape": r"^[A-Z][a-z]{3}[A-Z][a-z]{2} [A-Z]{2} [a-z]+ [a-z]+ [a-z]{2} '[a-z]+[A-Z][a-z]+' [a-z]+$",
             "names": ["no_on_screen"],
             "near_after": [[name, _SET_EDIT] for name in (
                 "set_on_screen", "set_base_ovl", "set_cursor", "set_font_idx", "set_caret_color", "set_selection_bg_color",
                 "set_disabled_selection_bg_color", "set_selected_color", "set_unselected_color",
                 "set_disabled_selected_color", "set_disabled_unselected_color", "set_select_all", "set_end_selection")]},
            {"shape": r"^<[a-z]%i><[a-z]%i>%s$", "names": ["shown"]},
            {"shape": r"^<[a-z]%i><[a-z]%i>%s<[a-z]%i>%s<[a-z]%i>%s$", "names": ["shown_selected"]},
        ],
        "override": [
            {"shape": r"^[A-Z][a-z]+ [a-z]{2} [a-z]{3} [a-z] [a-z]+ \([a-z]+ [a-z]+ [a-z]+ [a-z]{3} [a-z]+ [a-z]+\)$",
             "names": ["not_circle"]},
        ],
        "combiner": [
            {"shape": r"^[A-Z][a-z]{6}[A-Z][a-z]{7} [A-Z]{2}s [a-z]+ [a-z]+ [a-z]{2} '[a-z]+[A-Z][a-z]+' [a-z]+$",
             "names": ["no_rgb_source", "no_alpha_source", "no_on_screen", "no_rgb_ovl", "no_alpha_ovl"]},
            {"shape": r"^[A-Z][a-z]+ [a-z]{3} [a-z]{4} [a-z]{3} [a-z]{3} [a-z]{3} [a-z]{4} [a-z]{4}\r\n[a-z]+: %s\r\n[a-z]+: %s$",
             "names": ["dest_size"], "breaks": True,
             # (Each size line's caption lies just after it.)
             "near_after": [["dest_size_where", r"^[A-Z][a-z]+[A-Z][a-z]+::[A-Z][a-z]+$"]]},
            {"shape": r"^[A-Z][a-z]+ [a-z]{3} [a-z]{3} [a-z]{3} [a-z]{4} [a-z]{4}\r\n[A-Z]{3}: %s, %s\r\n[A-Z][a-z]+: %s, %s$",
             "names": ["sources_size"], "breaks": True,
             "near_after": [["sources_size_where", r"^[A-Z][a-z]+[A-Z][a-z]+::[A-Z][a-z]+$"]]},
            # (How the program writes a rectangle into such a line; game 32 spells it with %i.)
            {"shape": r"^\(%[di], %[di], %[di], %[di]\) - %[di]x%[di]$", "names": ["rect_text"]},
        ],
        "intgrid": [
            {"shape": r"^[A-Z][a-z]{2}[A-Z][a-z]{3} [A-Z]{2} [a-z]+ [a-z]+ '[A-Za-z]+' [a-z]{2} [a-z]{2} [a-z] [A-Za-z][a-z]+$",
             "names": ["need_ovl", "need_sources", "need_area", "need_tile_size"]},
            {"shape": r"^[A-Z][a-z]+ [a-z]+ [a-z]+ '[a-z]+' [a-z]{2} [a-z]{2} [a-z]{2} [a-z]{3}$",
             "names": ["source_min", "source_max", "source_source"]},
            {"shape": _SET_GRID, "names": ["set_area", "set_ovl", "set_dimensions", "set_tile_size", "set_fill", "set_min",
                                           "set_max", "set_sum"]},
        ],
        "game": [
            {"shape": r"^[A-Z][a-z]{2}[A-Z][a-z]{3}[A-Z][a-z]{5}[A-Z][a-z]{10}W$", "names": [None],
             "near_before": [["exe_ending", r"^\.[a-z]{3}$"], [None, r"^[A-Z][a-z]{2}[A-Z][a-z]{6}[A-Z][a-z]{5}[A-Z][a-z]{6}$"]]},
            # (A name Game does not take, set by a script.)
            {"shape": r"^[A-Z][a-z]{4} %s [a-z]{2} [a-z]{3} [a-z]{8} [a-z]{2} [A-Z][a-z]{3} $", "names": ["set_field"]},
        ],
    }


def _inventory_texts():
    return [
        {"shape": r"^[A-Z][a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]{2} [a-z]+ %s$", "names": ["set_field"]},
        # (Add's second argument neither of its two words, games 29 to 32.)
        {"shape": r'^[A-Z][a-z]+:[A-Z][a-z]+ [a-z]+ [a-z]+, [a-z]{2} [a-z]+, [a-z]{2} [a-z]+ [a-z]{2} [a-z]{2} "[a-z]+" [a-z]{2} "[a-z]+"$',
         "names": ["add_where"]},
        {"shape": r"^[A-Z][a-z]+ [a-z]{2} [a-z]+ %s [a-z]{3} [a-z]+ [a-z]{3} [a-z]+ %s [a-z]{3} [a-z]{4} [a-z]{4} [a-z]{2} [a-z]{3} [a-z]{4} [a-z]{4}$",
         "names": ["both_forced"],
         # (The lines' captions, each just after its first line.)
         "near_after": [["both_forced_where", r"^[A-Z][a-z]+[A-Z][a-z]+::[A-Z][a-z]+$"]]},
        {"shape": r"^[A-Z][a-z]+ [a-z]{4} %s [a-z]{2} [a-z]{4} [a-z]{4} [a-z]{4} %s [a-z]{2} [a-z]+ [a-z]+ [a-z]{2} [a-z]{4}$",
         "names": ["forced_hand", "forced_face"]},
        # (The two forced lines' caption, the one text of its shape.)
        {"shape": r"^[A-Z][a-z]+::[A-Z][a-z]+[A-Z][a-z]+[A-Z][a-z]+::[A-Z][a-z]+$", "names": ["forced_where"]},
        {"shape": r"^[A-Z][a-z]{3} %s [a-z]{3} [a-z]+ [a-z]{5} [a-z]{5} %s$", "names": [None],
         "near_before": [["hand", r"^[a-z]{4}$"], ["face", r"^[a-z]{4}$"]]},
    ]


def _record_texts(form):
    with_process_record = form != "autotext_boot_script"
    slider_fields = (["set_hs", "set_knob_ovl", "set_base_ovl", "set_percent"] + (["set_knob_step"] if with_process_record else [])
                     + ["set_knob_max", "set_knob_area"])
    polar = form == "loose_scripts"
    return {
        "ar-fields": [
            {"shape": r"^[A-Z][a-z]+ [a-z]{3} [a-z]{5}[A-Z][a-z]{2}[A-Z][a-z]{8} [a-z]+ [a-z]{2} [a-z]{2} [A-Z]{2}$",
             "names": ["set_local_inv_transform"],
             "near_after": [[name, _SET_AR] for name in ("set_name", "set_enabled", "set_visible", "set_paused",
                                                          "set_alpha", "set_transform", "set_inv_transform")]},
            {"shape": r"^[A-Z][a-z]+ [a-z]{3} [a-z]+ '[a-z]{5}[A-Z][a-z]{8}' [a-z]{2} [a-z]{2} [A-Z]{2} [a-z]+ [a-z]{2} [a-z]{3} [a-z]+$",
             "names": ["local_transform_stages"]},
            {"shape": r"^[A-Z][a-z]+ [a-z]{3} [a-z]+ '[a-z]{3}[A-Z][a-z]{3}' [a-z]{2} [a-z]{2} [A-Z]{2}$",
             "names": ["get_sin_lerp", "set_sin_lerp"]},
            {"shape": r"^[A-Z]{2} [a-z]+ [a-z]+ [a-z]+ [a-z] [a-z]+ [a-z]{2} [a-z]{3} [a-z]+ '%s'$", "names": ["stage_unknown"]},
            {"shape": r"^[A-Z]{2} [a-z]+ [a-z]+ [a-z] [a-z]+ [a-z]{2} [a-z]{3} [a-z]+ '%s'$", "names": ["stage_twice"]},
            {"shape": r"^[A-Z][a-z]+ [a-z] [a-z]+ [a-z]{2} [a-z]{3} [a-z]+$", "names": ["table_expected"]},
            # (A making table naming one of the kind's methods, or holding a key that is not a text.)
            {"shape": r"^[A-Z][a-z]{4} '%s' [a-z]{2} [a-z]{3} [a-z]{8} [a-z]{2} [a-z]{8}$", "names": ["make_method"]},
            {"shape": r"^[A-Z] [a-z]{3}-[a-z]{6} [a-z]{3} [a-z]{3} [a-z]{4} [a-z]{3} [a-z] [a-z]{5} [a-z]{2} [a-z]{3} [A-Z]{2} %s$",
             "names": ["make_key"]},
            # (The warning when a given localName is not kept; its caption lies just after.)
            {"shape": r"^[A-Z][a-z]+ [a-z]+ [a-z]+ [a-z]+[A-Z][a-z]+ '%s' [a-z]+ [a-z]+ [a-z]+ '%s'$", "names": ["name_not_kept"],
             "near_after": [["name_not_kept_where", r"^[A-Z]{2}::[A-Z][a-z]{3}::[A-Z][a-z]{3}$"]]},
            # (A sound record's PlayInstance whose group is none, games 29 to 32.)
            {"shape": r"^[A-Z][a-z]{4} [A-Z]{2} [a-z]{6} [a-z]{4} [a-z]{2} [a-z]{8} [a-z]{7} [a-z]{3} '[a-z]{5}' [a-z]{5} [a-z]{2} [a-z]{3} [a-z] [a-z]{5} [a-z]{5}$",
             "names": ["instance_group"], "may_lack": form == "autotext_boot_script"},
            # (A sound record made with a `sounds` table holding nothing, games 26 to 32.)
            {"shape": r"^'[a-z]{6}' [a-z]{5} [a-z]{4} [a-z]{4} [a-z]{3} [a-z]{2} [a-z]{4} [a-z]{6} [a-z]{2} [a-z]{3} [a-z]{5}$",
             "names": ["sounds_empty"]},
            # (A sound record made with neither a channel nor a group, games 29 to 32; games 26 to 28's programs have no
            # such check.)
            {"shape": r"^[A-Z][a-z]{4} [A-Z]{2} [a-z]{4} [a-z]{4} [a-z]{6} '[a-z]{7}' [a-z]{2} '[a-z]{5}' [a-z]{7}\.$",
             "names": ["no_channel_or_group"], "may_lack": form == "autotext_boot_script"},
        ],
        # (An overlay's Draw, Copy, DeleteCopy, GetCopies and DefaultRects cannot be
        # set, games 31 and 32, in the order they lie; game 30's program has no copies.)
        "overlay": [
            {"shape": _SET_OVERLAY % r"[A-Z][a-z]{5}[A-Z][a-z]{3}", "names": ["set_delete_copy"], "may_lack": form == "dict_script",
             "near_before": [["set_draw", _SET_OVERLAY % r"[A-Z][a-z]{3}"], ["set_copy", _SET_OVERLAY % r"[A-Z][a-z]{3}"]],
             "near_after": [["set_get_copies", _SET_OVERLAY % r"[A-Z][a-z]{2}[A-Z][a-z]{5}"],
                            ["set_default_rects", _SET_OVERLAY % r"[A-Z][a-z]{6}[A-Z][a-z]{4}"]]},
            # (Game 30's program has only Draw's error and
            # DefaultRects' just after it; Draw's is placed by that order, which games 31 and 32 (Copy's after it)
            # lack. DefaultRects' fits one text in each of the three.)
            {"shape": r"^[A-Z][a-z]+ [a-z]{3} [a-z]+ '[A-Z][a-z]{3}' [a-z]{2} [a-z]{2} [a-z]{7} [A-Z]{2}$", "names": ["set_draw"],
             "then": [_SET_OVERLAY % r"[A-Z][a-z]{6}[A-Z][a-z]{4}"], "may_lack": True},
            {"shape": _SET_OVERLAY % r"[A-Z][a-z]{6}[A-Z][a-z]{4}", "names": ["set_default_rects"]},
        ] if form in ("dict_script", "loose_scripts") else [
            # (Games 26 to 29's overlay setter has Draw's error only, told apart from
            # the override's like-shaped error by the kind's word, of seven letters.)
            {"shape": r"^[A-Z][a-z]+ [a-z]{3} [a-z]+ '[A-Z][a-z]{3}' [a-z]{2} [a-z]{2} [a-z]{7} [A-Z]{2}$", "names": ["set_draw"]},
        ],
        # (A rectangle's Align given a side it does not know, across then down, games 29 to 32.)
        "rect": [
            {"shape": r"^[A-Z][a-z]{7} '[a-z]{4}', '[a-z]{6}' [a-z]{2} '[a-z]{5}'$", "names": ["align_horizontal"],
             "may_lack": form == "autotext_boot_script"},
            {"shape": r"^[A-Z][a-z]{7} '[a-z]{3}', '[a-z]{6}' [a-z]{2} '[a-z]{6}'$", "names": ["align_vertical"],
             "may_lack": form == "autotext_boot_script"},
        ],
        # (Sound:Stop given a name that is neither a channel nor a channel group,
        # games 27 to 32; game 26's program has no such error. Its first word told apart from a like-shaped one by its
        # fourth letter.)
        "sound-errors": [
            {"shape": r"^[A-Z][a-z]{2}[n-z][a-z]{3} '%s' [a-z]{4} [a-z]{3} [a-z]{5}$", "names": ["no_channel"],
             "may_lack": form == "autotext_boot_script"},
        ] + ([
            # (A channel group given to GetVolume, games 26 to 28; game 29's program, of the later sound system, has
            # none.)
            {"shape": r"^[A-Z][a-z]+ [a-z]+ [A-Z][a-z]+ [A-Z][a-z]+ [a-z]+ [A-Z][a-z]+[A-Z][a-z]+\.$",
             "names": ["group_volume"], "may_lack": True},
        ] if form == "autotext_boot_script" else []),
        # (A number divided by a vector, and a vector's part read or written by a number other than 1 to 4, games 26 to
        # 31; game 32 has no vector.)
        "vector-errors": [] if form == "loose_scripts" else [
            {"shape": r"^[A-Z][a-z]+ [a-z]+ [a-z] [a-z]+ [a-z]+ [a-z] [a-z]+$", "names": ["scalar_divide"]},
            {"shape": r"^[A-Z][a-z]{5} [a-z]{4} [a-z]{2} \[1, 4\]$", "names": ["part_number"]},
        ],
        # (A matrix's row written by a number other than 1 to 4, and Matrix:New given neither 16 numbers, 4 vectors nor
        # 1 matrix, games 26 to 31.)
        "matrix-errors": [] if form == "loose_scripts" else [
            {"shape": r"^[A-Z][a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ %i$", "names": ["no_field"]},
            {"shape": r"^[A-Z][a-z]{7} [a-z]{3} [a-z]{4} [a-z]{2} [a-z]{4} [a-z]{4} [0-9]{2} [a-z]{7}, [0-9] [a-z]{7} "
                      r"[a-z]{2} [0-9] [a-z]{6}, [a-z]{3} %i [a-z]{10}\.$", "names": ["make_count"]},
        ],
        # (A matrix's TransformCoord and TransformNormal given neither two numbers nor anything with x and y, games 26
        # to 31.)
        "point-reader": [
            {"shape": r"^[A-Z][a-z]{8} [a-z]{4} [a-z]{2} [a-z] [a-z]{5}$", "names": ["not_table"]},
            {"shape": r"^[A-Z][a-z]{4} [a-z]{4} [a-z]{4} '[a-z]' [a-z]{3} '[a-z]' [a-z]{6}$", "names": ["no_xy"]},
        ] if form != "loose_scripts" else [],
        # (Game 32's Matrix:New given neither five numbers nor one matrix.)
        "srt": [
            {"shape": r"^[A-Z][a-z]{7} [a-z]{3} [a-z]{4} [a-z]{2} [a-z]{4} [a-z]{4} [0-9] [a-z]{7} [a-z]{2} [0-9] [a-z]{6}, [a-z]{3} %i [a-z]{10}\.$",
             "names": ["make_count"]},
            # (A field of an ND.SRT value read, by a text key, a number key or any other; the
            # type's and its helper's registered names.)
            {"shape": r"^%s [a-z]+ [a-z]{3} [a-z]+ [a-z]+ '%s'$", "names": ["no_field"]},
            {"shape": r"^%s [a-z]+ [a-z]{3} [a-z]+ [a-z]+ %f$", "names": ["no_field_number"], "trail": ["no_field_other"]},
            {"shape": r"^[A-Z]{2}\.[A-Z]{3}[A-Z][a-z]{5}$", "names": ["helper_type"]},
        ] if form == "loose_scripts" else [],
        "slider": [
            {"shape": r"^[A-Z][a-z]+ [A-Z]{2} [a-z]+ [a-z]+ [a-z] '[a-z]{4}[A-Z][a-z]{2}' [a-z]+$", "names": ["no_knob"],
             "near_before": [["no_hs", _HS_FIELD]],
             "near_after": [["no_area", r"^[A-Z][a-z]+ [A-Z]{2} [a-z]+ [a-z]{2} [a-z]+ [a-z] [a-z]+[A-Z][a-z]+ [a-z]{2} [a-z] [a-z]+ [a-z]+ [a-z]+[A-Z][a-z]+ [a-z]+$"]]
                           + [[name, _SET_SLIDER] for name in slider_fields]
                           + [["knob_fit", r"^[A-Z][a-z]+ %s [a-z]+ [a-z]+ [a-z]+ [a-z]+ [a-z]+ %s$"],
                              ["init_range_where", r"^[A-Z][a-z]+::[A-Z][a-z]+[A-Z][a-z]+$"]]},
        ],
        "button": [
            {"shape": r"^[A-Z][a-z]+ [a-z]{3} [a-z]+ '[a-z]{2}[A-Z][a-z]{2}' [a-z]{2} [a-z] [a-z]+ [A-Z]{2}$", "names": [None],
             "near_before": [["no_hs", _HS_FIELD]]},
            {"shape": r"^[A-Z][a-z]+ [a-z]{3} [a-z]+ '[a-z]{2}[A-Z][a-z]{3}' [a-z]{2} [a-z] [a-z]+ [A-Z]{2}$",
             "names": ["set_is_left"]},
        ],
        "sink": [{"after": "handleKeys", "names": ["cursor"]}],
        "inventory": _inventory_texts(),
        "sound-groups": [
            {"before": "SetGroupVolume", "names": ["voice", "effects", "music"]},
            {"shape": r"^[A-Z][a-z]{6} [a-z]{5} [a-z]{4} %s$", "names": [None], "gap": 0,
             "near_after": [["voice", _UPPER], ["effects", _UPPER], ["music", _UPPER]]},
        ],
        "animator": [
            {"shape": r"^[A-Z][a-z]+ [a-z]{2} [a-z]{2} [A-Z][a-z]+ [a-z]+ [a-z]+ %s$", "names": ["no_function"],
             "near_after": [["no_stage", r"^[A-Z][a-z]+ [a-z]{2} [a-z]{2} [A-Z][a-z]+ [A-Z][a-z]+ %i$"]]},
            {"shape": r"^[A-Z][a-z]+ [A-Z][a-z]+ [a-z]{2} [A-Z][a-z]+ %d [a-z]{2} [a-z]{2} [a-z]{3} [a-z]+ [a-z]{2} [a-z]+\. [A-Z][a-z] [a-z]+ [a-z]{2} [a-z]+\.$",
             "names": ["alpha_blending", "scale_blending", "rotation_blending", "translation_blending"]
                      + (["polar_blending"] if polar else [])},
            {"shape": r"^[A-Z][a-z]+ [a-z]{3} [a-z] [a-z]+'[a-z] [a-z]+ [a-z]+ [a-z]+'[a-z] [a-z]+$",
             "names": ["set_while_blending"]},
            {"shape": r"^[A-Z][a-z]+ [a-z]{2} [a-z]{2} [a-z]{3} %s [a-z]{2} [A-Z][a-z]+ [A-Z][a-z]+ [A-Z][a-z]+\.$",
             "names": ["no_key_alpha"] + (["no_key_polar"] if polar else []) + ["no_key_rotation", "no_key_scale",
                                                                                 "no_key_translation"]},
        ],
        # (Games 30 to 32's Process record: the start's error line for a program file not there, and the command
        # line's two switch words, the developer harness's and the one its Process record starts the game's own
        # program with. The start's error line's caption lies just after its words.)
        **({"process": [
            {"shape": r"^[A-Z][a-z]{4} [a-z]{2} [a-z]{3} [a-z]{3} '%s' [a-z]{3} [a-z]{3} [a-z]{4} [a-z]{4} [a-z]{3} [a-z]{5}$",
             "names": ["exe_missing"],
             "near_after": [["caption", r"^[A-Z]{2}::[A-Z][a-z]{6}::[A-Z][a-z]{2}[A-Z][a-z]{3}$"]]},
            {"shape": r"^/[a-z]{7}$", "names": ["sidecar_switch"], "near_after": [["game_switch", r"^/[a-z]{4}$"]]},
        ]} if with_process_record else {}),
        # (Log:Warn's caption form, a file and a line (games 26 to 32); Log:Format's and Log:Stack's error lines and
        # their captions (games 31 and 32 only, game 30's program lacking them).)
        "log": [{"shape": r"^%s\.%i$", "names": ["warn_where"]}]
               + ([{"shape": r"^[A-Z][a-z]{5} [a-z]{6} [a-z]{6}: %s$", "names": ["format_failed"], "may_lack": True,
                    "near_after": [["format_where", r"^[A-Z][a-z]{2}::[A-Z][a-z]{5}$"],
                                   ["stack_where", r"^[A-Z][a-z]{2}::[A-Z][a-z]{4}$"],
                                   ["traceback_failed", r"^[A-Z][a-z]{5} [a-z]{5} [a-z]{9}: %s$"]]}] if with_process_record else []),
        **_interface_texts(),
    }


# "autotext_boot_script" (games 26 on): the interface is fully scripted (AUTOTEXTBOOT_SC starts the text table; there
# are no panel files). nd26 is the earliest known game. CONVOSYSTEM_SC distinguishes it from any non-conversation
# game. DICT_SC is absent ("dict_script", of games 30 and 31, requires it); that absence guards against nd30 and
# nd31, which hold it. Known games: nd26 (also has BOOT_SC), nd27-29 (lack BOOT_SC; nd28-29 also have BRAIN_SC).
ENGINES.append({
    "form": "autotext_boot_script",
    "signature": {
        "archive": "CIF FILE HerInteractive",
        "scripts": ("AUTOTEXTBOOT_SC", "CONVOSYSTEM_SC"),
        "scripts_lacking": ("DICT_SC",),
    },
    "records": {},
    "controls": {"keyboard": True},
    "program_texts_by_place": dict(_scripted_texts(False), **_record_texts("autotext_boot_script"), **_type_texts("autotext_boot_script")),
})


# "dict_script": the interface too is built by scripts, from scenes; video is of the later kind. The screen is
# 1024 by 768.
ENGINES.append({
    "form": "dict_script",
    "signature": {
        "archive": "CIF FILE HerInteractive",
        "scripts": ("BRAIN_SC", "CLASS_SC", "DICT_SC", "CONVOSYSTEM_SC"),
    },
    "records": {},
    "controls": {"keyboard": True},
    "program_texts_by_place": dict(_scripted_texts(True), **_record_texts("dict_script"), **_type_texts("dict_script")),
})

# "loose_scripts": scripts are standalone CIF FILE entries rather than a monolithic archive; known game: nd32
# (game 32, 2015).  MANAGER_MAIN_SC (not MANAGERMAIN_SC) starts the main manager stream.
ENGINES.append({
    "form": "loose_scripts",
    "signature": {
        "loose_scripts": ("AUTOTEXTBOOT_SC", "MANAGER_MAIN_SC", "REBOOT_SC"),
        "loose_scripts_lacking": ("MANAGERMAIN_SC",),
    },
    "records": {},
    "controls": {"keyboard": True},
    "program_texts_by_place": dict(_scripted_texts(True), **_record_texts("loose_scripts"), **_type_texts("loose_scripts")),
})


# The pointer classes of the scripted engines: each pointer name a game's cursor script defines (CursorInit:Create),
# with the class the modern view is told, in the vocabulary every engine shares: look, zoom, touch, take, apply, grab,
# talk, item, carry, pay, hide, arrow, none, and with a way go, rotate and nudge ("class:way"). Each class is taken
# from what the scripts do with the pointer and from its picture. Names
# are matched whatever their capitals; a name ending in "*" covers every name it begins; a later game's lit form
# (a name ending in "Hot") takes its plain name's class unless listed itself; a pointer whose picture is the "None"
# pointer's is shown as none (the prelude's rule).
_SCRIPT_POINTERS = {
    "MagGlass": "look", "MagGlassHot": "zoom",
    "Manipulate": "touch", "Point": "touch", "PuzManipulate": "touch", "PuzManipulateAlt": "touch", "PuzPoint": "touch",
    "Inventory": "take", "UseInventory": "apply",
    "Grab": "grab", "PuzGrab": "grab",
    "Convo": "talk",
    "Up": "go:up", "Down": "go:down", "Left": "go:turn-left", "Right": "go:turn-right", "Back": "go:back",
    "Forward": "go:forward", "ForwardLeft": "go:forward", "ForwardRight": "go:forward", "UTurn": "go:around",
    "LeftNode": "go:turn-left", "RightNode": "go:turn-right", "LeftCorner": "go:left", "RightCorner": "go:right",
    "RotateLeft": "rotate:turn-left", "RotateRight": "rotate:turn-right",
    "PuzLeftRotate": "rotate:turn-left", "PuzRightRotate": "rotate:turn-right",
    "PuzUp": "nudge:up", "PuzDown": "nudge:down", "PuzLeft": "nudge:left", "PuzRight": "nudge:right",
    "PuzUpLeft": "nudge:up-left", "PuzUpRight": "nudge:up-right", "PuzDownLeft": "nudge:down-left",
    "PuzDownRight": "nudge:down-right",
    "Menu": "arrow", "PuzMenu": "arrow", "Nothing": "arrow", "Computer": "arrow",
    "None": "none",
    "Money": "pay", "ManipDollar": "pay", "ManipPound": "pay", "ManipEuro": "pay", "ManipKronur": "pay",
    "Candy": "carry", "Brush": "carry", "BrushUp": "carry", "BrushDown": "carry", "DustyBrushUp": "carry",
    "DustyBrushDown": "carry", "Tape": "carry", "Lockpick": "carry", "Card": "carry", "MallotUp": "carry",
    "MallotDown": "carry", "PuzFolder": "carry",
    "Sneak": "hide",
    "INV_*": "item",
}
# (The second Dossier game's own: its kit's tools and items are pointers named as the items are, drawn as the plain
# arrow, shown while one is in hand; its inspect pointer looks closer, its glove pops the bubbles, and its bomb is the
# bomb puzzle's object in hand.)
_SCRIPT_POINTERS_KIT = dict(_SCRIPT_POINTERS, **{
    "Inspect": "zoom", "Glove": "touch", "Bomb": "carry",
    **{name: "item" for name in ("Pull", "Press", "Lift", "Turn", "Scratch", "Item1", "TeaPrep", "LetterOpener",
                                 "TaskList", "UVBulb", "CAEMBADS", "KeyHint", "DrwrKey", "PaperCompound", "Clipboard",
                                 "Phone")},
})
for _engine in ENGINES:
    if _engine["form"] in ("arx_scripts", "sequencer_script", "phase_engine_script", "area_manager_script", "autotext_boot_script", "dict_script", "loose_scripts"):
        _engine["pointers"] = {"classes": dict(_SCRIPT_POINTERS)}
    elif _engine["form"] == "filter_ar_script":
        _engine["pointers"] = {"classes": dict(_SCRIPT_POINTERS_KIT)}
