# Part of the Krolmeister Project (2019-2026).

# The portable engine core (DD-006). Builds without the Android Gradle project.
cmake_minimum_required(VERSION 3.16...3.22.1)

project(krolcore LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# (Warnings and the like are asked for in each compiler's own words: GCC and Clang build the Android and browser
# clients, Microsoft's compiler the Windows one. The choice is by compiler, not by platform. Microsoft's compiler is
# also told that the sources are UTF-8, that the large files may hold more sections than its default, and not to
# warn of the C library's older functions.)
set(KROL_WARNINGS "$<IF:$<CXX_COMPILER_ID:MSVC>,/W3,-Wall;-Wextra>")
add_compile_options("$<$<CXX_COMPILER_ID:MSVC>:/utf-8;/bigobj>")
add_compile_definitions("$<$<CXX_COMPILER_ID:MSVC>:_CRT_SECURE_NO_WARNINGS;NOMINMAX>")

# A build with KROL_TEST_TOOLS is a build for tests: it has the command-line test tools (krolassets, kroltouch, krolreplies, krolrun,
# krollua, below) and the engine's test aids (src/testaids/query.h), in the core and in everything built on it.
# A client for players is built with it off and has neither. The one way to make such a build is
# tools/build_test_tools.py (docs/engine.md).
option(KROL_TEST_TOOLS "Build the test tools and the engine's test aids" OFF)

# A build with KROL_AUTHORING is the player the NEO editor opens: NEO's authoring aids (the editor's link to the game
# playing: the inspector, breakpoints, jumps to a story point, snapshots and hot reload; src/neo/runtime/50 and after,
# KROL_NEO_AUTHORING_PARTS below, and the engine's side of them under KROL_AUTHORING). Off in every client for
# players; on in the web-authoring build (krolmeister-emu/tools/build_clients.py web-authoring) and in a build for
# tests, whose krolneo drives the same link.
option(KROL_AUTHORING "Build NEO's authoring aids (the editor's link to a game playing)" OFF)
if(KROL_TEST_TOOLS)
    set(KROL_AUTHORING ON)
endif()

# The flavors (DD-049): KROL_EMULATION builds the engines that play the supported games (the chunk engine and the Lua
# engine), KROL_NEO the engine for new games (NEO, src/neo). EMU is emulation alone, NEO is NEO alone, MONO (both on,
# the default) is both. The switches are apart from KROL_TEST_TOOLS. NEO's code is never in an EMU build.
option(KROL_EMULATION "Build the engines that play the supported games" ON)
option(KROL_NEO "Build NEO, the engine for new games" ON)
if(NOT KROL_EMULATION AND NOT KROL_NEO)
    message(FATAL_ERROR "A build needs KROL_EMULATION, KROL_NEO or both")
endif()

# What every flavor shares: the package container, pictures, sounds and films, typefaces, the mixer, input.
set(KROL_SHARED_SOURCES
    src/media/bink1.cpp
    src/media/bink2.cpp
    src/archive/ciftree.cpp
    src/base/bytes.cpp
    src/base/sha256.cpp
    src/base/json.cpp
    src/archive/lzss.cpp
    src/media/media.cpp
    src/archive/package.cpp
    src/archive/zip.cpp
    src/base/platform_posix.cpp
    src/base/platform_windows.cpp
    src/media/vorbis.c
    src/input/keyboard.cpp
    src/input/touch.cpp
    src/game/audio.cpp
    src/game/awards.cpp
    src/game/picture_files.cpp
    src/game/data.cpp
    src/game/gfx.cpp
    src/game/native_text.cpp
    src/game/resources.cpp
    src/game/typefaces.cpp
)
# The chunk engine (the games whose logic is in their data chunks), in the emulation flavors only.
set(KROL_CHUNK_SOURCES
    src/chunk/puzzles/unbuilt_puzzle.cpp
    src/chunk/puzzles/build.cpp
    src/chunk/puzzles/turning.cpp
    src/chunk/puzzles/telephone.cpp
    src/chunk/puzzles/locks.cpp
    src/chunk/puzzles/word_puzzles.cpp
    src/chunk/puzzles/sorting.cpp
    src/chunk/puzzles/pieces.cpp
    src/chunk/puzzles/drawing.cpp
    src/chunk/puzzles/board_games.cpp
    src/chunk/puzzles/mazes.cpp
    src/chunk/puzzles/skill_games.cpp
    src/chunk/puzzles/courses.cpp
    src/chunk/puzzles/devices.cpp
    src/chunk/puzzles/scene_areas.cpp
    src/chunk/puzzles/raycast_maze.cpp
    src/chunk/records/records.cpp
    src/chunk/records/records_conversations.cpp
    src/chunk/records/records_movies.cpp
    src/chunk/records/records_game.cpp
    src/chunk/records/records_flags.cpp
    src/chunk/records/records_inventory.cpp
    src/chunk/records/records_pictures.cpp
    src/chunk/records/records_scene.cpp
    src/chunk/records/records_sound.cpp
    src/chunk/records/records_text.cpp
    src/chunk/records/records_timers.cpp
    src/chunk/records/records_phone.cpp
    src/chunk/records/records_notebook.cpp
    src/chunk/records/records_map.cpp
    src/chunk/phone.cpp
    src/chunk/camera_phone.cpp
    src/chunk/engine/engine.cpp
    src/chunk/engine/engine_effects.cpp
    src/chunk/engine/engine_pointer.cpp
    src/chunk/engine/engine_render.cpp
    src/chunk/engine/engine_frame_text.cpp
    src/chunk/engine/engine_frame_inventory.cpp
    src/chunk/engine/engine_makers.cpp
    src/chunk/engine/engine_view.cpp
    src/chunk/engine/engine_presentation.cpp
    src/chunk/engine/engine_boot.cpp
    src/chunk/engine/engine_input.cpp
    src/chunk/engine/engine_menu.cpp
    src/chunk/engine/engine_notebook.cpp
    src/chunk/engine/engine_panels.cpp
    src/chunk/engine/engine_save.cpp
    src/chunk/engine/engine_films.cpp
    src/chunk/engine/engine_camera.cpp
    src/chunk/engine/engine_save_screens.cpp
    src/chunk/engine/engine_scene.cpp
    src/chunk/engine/engine_map_clock.cpp
    src/chunk/engine/engine_state.cpp
    src/chunk/engine/engine_characters.cpp
    src/chunk/engine/engine_sound.cpp
    src/chunk/engine/engine_streams.cpp
    src/chunk/engine/engine_cheat.cpp
    src/chunk/engine/engine_launcher.cpp
    src/chunk/engine/engine_palette.cpp
    src/chunk/engine/engine_program_end.cpp
    src/chunk/engine/engine_screen_pictures.cpp
    src/chunk/engine/engine_dialogs.cpp
    src/chunk/engine/engine_phone_book.cpp
    src/chunk/engine/engine_timers.cpp
    src/chunk/exelogic.cpp
    src/chunk/features.cpp
    src/chunk/outline.cpp
    src/chunk/text.cpp
    src/chunk/ndui.cpp
)
add_library(krolcore STATIC ${KROL_SHARED_SOURCES})
if(KROL_EMULATION)
    target_sources(krolcore PRIVATE ${KROL_CHUNK_SOURCES})
    target_compile_definitions(krolcore PUBLIC KROL_EMULATION=1)
    # Each title's behavior switches (data/game-features.json, see src/base/game_features.h) are put into the program
    # as text when the build is configured, so every client and test tool carries the same table.
    file(READ data/game-features.json KROL_GAME_FEATURES_HEX HEX)
    string(REGEX REPLACE "([0-9a-f][0-9a-f])" "char(0x\\1)," KROL_GAME_FEATURES_BYTES "${KROL_GAME_FEATURES_HEX}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS data/game-features.json)
    configure_file(src/base/game_features_table.cpp.in ${CMAKE_CURRENT_BINARY_DIR}/game_features_table.cpp @ONLY)
    target_sources(krolcore PRIVATE src/base/game_features.cpp ${CMAKE_CURRENT_BINARY_DIR}/game_features_table.cpp)
endif()
if(KROL_NEO)
    target_compile_definitions(krolcore PUBLIC KROL_NEO=1)
endif()
target_include_directories(krolcore PUBLIC src)
if(KROL_TEST_TOOLS)
    target_compile_definitions(krolcore PUBLIC KROL_TEST_TOOLS=1)
    if(KROL_EMULATION)
        target_sources(krolcore PRIVATE src/testaids/engine_query.cpp)
    endif()
endif()

# Bink video and its sound are decoded by the core's own decoders (bink1.cpp, bink2.cpp, DD-008): the core
# needs no library from outside for them, and names no platform.
target_compile_options(krolcore PRIVATE ${KROL_WARNINGS})
# Third-party decoders are not held to our warning level.
set_source_files_properties(src/media/vorbis.c PROPERTIES COMPILE_OPTIONS "$<IF:$<C_COMPILER_ID:MSVC>,/w,-w>")
set_source_files_properties(src/media/media.cpp PROPERTIES COMPILE_OPTIONS "$<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wno-unused-function>")
# (Text is set the same on every platform, as the Lua games' play depends on where its lines break: see KROL_SAME_MATH.)
set_source_files_properties(src/game/typefaces.cpp PROPERTIES COMPILE_OPTIONS "$<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-ffp-contract=off>")

# The Lua interpreter, version 5.1.5, as its authors publish it (MIT license; see third_party/lua/COPYRIGHT). The
# later games keep their logic in scripts compiled for this version. Its files are used unchanged but for
# lundump.c, which is made to read the 4-byte lengths of scripts compiled by a 32-bit program, and luaconf.h,
# whose ^ operator takes the engine's own power function (both marked there); ltable.c is built through
# src/lua/ltable_numbers.c (below).
# The math the Lua games' play depends on, the same on every platform (DD-024): FDLIBM 5.3 (Sun's notice; see
# third_party/fdlibm/README.txt) and the engine's names for it (src/lua/krolmath.h). Its public names are renamed
# so they cannot be mistaken for the C library's; its bit-level reads need strict aliasing off. Fused
# multiply-adds are off here and in everything that computes play (below): Android's compiler makes them by
# default, and they round differently from the separate steps the other platforms take.
set(KROL_SAME_MATH "$<$<NOT:$<C_COMPILER_ID:MSVC>>:-ffp-contract=off>")
file(GLOB KROL_FDLIBM_SOURCES third_party/fdlibm/*.c)
add_library(krolfdlibm STATIC ${KROL_FDLIBM_SOURCES} src/lua/krolmath.c)
target_include_directories(krolfdlibm PRIVATE third_party/fdlibm PUBLIC src/lua)
target_compile_definitions(krolfdlibm PRIVATE __LITTLE_ENDIAN sin=fdlibm_sin cos=fdlibm_cos tan=fdlibm_tan atan=fdlibm_atan
                           floor=fdlibm_floor fabs=fdlibm_fabs copysign=fdlibm_copysign scalbn=fdlibm_scalbn
                           expm1=fdlibm_expm1 tanh=fdlibm_tanh)
target_compile_options(krolfdlibm PRIVATE "$<IF:$<C_COMPILER_ID:MSVC>,/w,-w;-fno-strict-aliasing;-ffp-contract=off>")

file(GLOB KROL_LUA_SOURCES third_party/lua/*.c)
# (ltable.c is built through src/lua/ltable_numbers.c, which includes it unchanged with the number hash a game
# chooses.)
list(REMOVE_ITEM KROL_LUA_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/third_party/lua/ltable.c)
add_library(krollualib STATIC ${KROL_LUA_SOURCES} src/lua/ltable_numbers.c src/lua/lua_libraries.cpp)
target_include_directories(krollualib PUBLIC third_party/lua)
target_link_libraries(krollualib PUBLIC krolfdlibm)
target_compile_options(krollualib PRIVATE ${KROL_SAME_MATH})
# (Android's hardened string checks stop the program inside the interpreter, so they are off for these files; the
# fault they report is not explained.)
target_compile_options(krollualib PRIVATE "$<IF:$<C_COMPILER_ID:MSVC>,/w,-w;-U_FORTIFY_SOURCE;-D_FORTIFY_SOURCE=0>")

# The engine for the games whose logic is in Lua scripts. Its own Lua (src/lua/prelude) is put into the
# program as text when the build is configured (src/lua/prelude/, in parts).
# The engine's own Lua is kept in parts, one folder for each text (src/lua/prelude/, src/lua/framework/), listed
# below in their order. The parts are joined into one text, and so into one chunk: every part after the first
# begins with the project's header line, which is left out. Where each part begins in the joined text (the LINE of
# "prelude:LINE" in Lua's messages) is written beside the generated file, in <name>-parts.txt.
function(krol_join_parts name)
    set(hex "")
    set(map "")
    set(line 1)
    set(first TRUE)
    foreach(part IN LISTS ARGN)
        file(READ ${part} text)
        string(REGEX MATCHALL "\n" ends "${text}")
        list(LENGTH ends count)
        if(first)
            file(READ ${part} bytes HEX)
            set(first FALSE)
        else()
            string(FIND "${text}" "\n" header_end)
            math(EXPR from "${header_end} + 1")
            file(READ ${part} bytes OFFSET ${from} HEX)
            math(EXPR count "${count} - 1")
        endif()
        string(APPEND hex "${bytes}")
        string(APPEND map "${line} ${part}\n")
        math(EXPR line "${line} + ${count}")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${part})
    endforeach()
    file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/${name}-parts.txt "${map}")
    set(KROL_JOINED_HEX "${hex}" PARENT_SCOPE)
endfunction()
# (The Lua engine, its Lua and Box2D are built in the emulation flavors only: from here to the matching endif. NEO
# alone builds its own Box2D in its block below.)
if(KROL_EMULATION)
# (Parts 81, 87 and the 91s are the test aids: only in a build for tests, KROL_TEST_TOOLS; a client's text is without them.)
set(KROL_PRELUDE_PARTS
    src/lua/prelude/01_preface.lua
    src/lua/prelude/02_stand_ins.lua
    src/lua/prelude/03_value_types.lua
    src/lua/prelude/04_screen_layout.lua
    src/lua/prelude/05_transform_coord_normal.lua
    src/lua/prelude/06_scale_turn_move_matrix.lua
    src/lua/prelude/07_quaternions.lua
    src/lua/prelude/08_paths.lua
    src/lua/prelude/09_sound_channels.lua
    src/lua/prelude/10_hand_and_pointer_shapes.lua
    src/lua/prelude/11_depth.lua
    src/lua/prelude/12_flags_numbers_texts.lua
    src/lua/prelude/13_lua_helpers_makers_log.lua
    src/lua/prelude/14_sounds_by_channel.lua
    src/lua/prelude/15_text_typefaces_colors.lua
    src/lua/prelude/16_scenes_and_records.lua
    src/lua/prelude/17_book_of_awards.lua
    src/lua/prelude/18_streams.lua
    src/lua/prelude/19_kept_between_sittings.lua
    src/lua/prelude/20_screenshots.lua
    src/lua/prelude/21_picture_points.lua
    src/lua/prelude/22_record_methods.lua
    src/lua/prelude/23_transformer.lua
    src/lua/prelude/24_timer.lua
    src/lua/prelude/25_record_fields.lua
    src/lua/prelude/26_making_records.lua
    src/lua/prelude/27_stream_depths_and_pointer.lua
    src/lua/prelude/28_record_frame.lua
    src/lua/prelude/29_timer_frame.lua
    src/lua/prelude/30_films.lua
    src/lua/prelude/31_talking_sheets.lua
    src/lua/prelude/32_transformer_frame.lua
    src/lua/prelude/33_physics.lua
    src/lua/prelude/34_sounds_and_captions.lua
    src/lua/prelude/35_frame_strips.lua
    src/lua/prelude/36_click_places.lua
    src/lua/prelude/37_override_and_process.lua
    src/lua/prelude/38_alignment_names.lua
    src/lua/prelude/39_interface.lua
    src/lua/prelude/40_player_settings.lua
    src/lua/prelude/41_interface_messages.lua
    src/lua/prelude/42_inventory.lua
    src/lua/prelude/43_scrolling_panels.lua
    src/lua/prelude/44_journal_and_tasks.lua
    src/lua/prelude/45_player_change.lua
    src/lua/prelude/46_player_clock.lua
    src/lua/prelude/47_hand_and_inventory.lua
    src/lua/prelude/48_saved_games.lua
    src/lua/prelude/49_engine_requests.lua
    src/lua/prelude/50_game_settings.lua
    src/lua/prelude/51_key_names.lua
    src/lua/prelude/52_scene_owned_records.lua
    src/lua/prelude/53_achievements.lua
    src/lua/prelude/54_players_and_games.lua
    src/lua/prelude/55_save_load_dialogs.lua
    src/lua/prelude/56_interface_words.lua
    src/lua/prelude/57_clicks_and_sliders.lua
    src/lua/prelude/58_scroll_bars.lua
    src/lua/prelude/59_interface_clicks.lua
    src/lua/prelude/60_interface_pointer.lua
    src/lua/prelude/61_focus_and_typing.lua
    src/lua/prelude/62_platform_requests.lua
    src/lua/prelude/63_list_box.lua
    src/lua/prelude/64_cheat_dialog.lua
    src/lua/prelude/65_place_music.lua
    src/lua/prelude/66_edit_box.lua
    src/lua/prelude/67_interface_keys.lua
    src/lua/prelude/68_interface_frame.lua
    src/lua/prelude/69_tooltips.lua
    src/lua/prelude/70_interface_drawing.lua
    src/lua/prelude/71_specks.lua
    src/lua/prelude/72_record_drawing.lua
    src/lua/prelude/73_conversations.lua
    src/lua/prelude/74_drawing.lua
    src/lua/prelude/75_stream_end.lua
    src/lua/prelude/76_mouse_and_stream_frame.lua
    src/lua/prelude/77_game_pointer.lua
    src/lua/prelude/78_clock_and_keys.lua
    src/lua/prelude/79_pointer_on_panel.lua
    src/lua/prelude/80_pointer_step_and_frame.lua
)
if(KROL_TEST_TOOLS)
    list(APPEND KROL_PRELUDE_PARTS src/lua/prelude/81_test_aids_jumps_and_pairs.lua)
endif()
list(APPEND KROL_PRELUDE_PARTS
    src/lua/prelude/82_modern_view.lua
    src/lua/prelude/83_modern_view_elements.lua
    src/lua/prelude/84_modern_view_captions.lua
    src/lua/prelude/85_platform_pointer_classes.lua
    src/lua/prelude/86_platform_controls_and_menu.lua
)
if(KROL_TEST_TOOLS)
    list(APPEND KROL_PRELUDE_PARTS src/lua/prelude/87_test_aids_self_play.lua)
endif()
list(APPEND KROL_PRELUDE_PARTS
    src/lua/prelude/88_game_start.lua
    src/lua/prelude/89_script_lua.lua
    src/lua/prelude/90_framework_handoff.lua
)
if(KROL_TEST_TOOLS)
    list(APPEND KROL_PRELUDE_PARTS
        src/lua/prelude/91_test_aids_puzzles.lua
        src/lua/prelude/91_test_aids_puzzles_kinds.lua
        src/lua/prelude/91_test_aids_puzzles_boards.lua
        src/lua/prelude/91_test_aids_puzzles_search.lua
        src/lua/prelude/91_test_aids_puzzles_play.lua
        src/lua/prelude/91_test_aids_puzzles_groups.lua
        src/lua/prelude/91_test_aids_puzzles_codes.lua
        src/lua/prelude/91_test_aids_puzzles_games.lua
    )
endif()
krol_join_parts(prelude ${KROL_PRELUDE_PARTS})
set(KROL_PRELUDE_HEX "${KROL_JOINED_HEX}")
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "char(0x\\1)," KROL_PRELUDE_BYTES "${KROL_PRELUDE_HEX}")
configure_file(src/lua/prelude.cpp.in ${CMAKE_CURRENT_BINARY_DIR}/prelude.cpp @ONLY)
# (And the Lua of the manager framework of games 26 to 32, src/lua/framework/, in parts, run after the prelude for
# those games.)
krol_join_parts(framework
    src/lua/framework/01_preface.lua
    src/lua/framework/02_record_own_fields.lua
    src/lua/framework/03_error_lines.lua
    src/lua/framework/04_log.lua
    src/lua/framework/05_record_state.lua
    src/lua/framework/06_startup_script_names.lua
    src/lua/framework/07_main_stream_name.lua
    src/lua/framework/08_message_hub.lua
    src/lua/framework/09_streams.lua
    src/lua/framework/10_scene_state_scripts.lua
    src/lua/framework/11_init_classes.lua
    src/lua/framework/12_bitmap_text.lua
    src/lua/framework/13_brain.lua
    src/lua/framework/14_achievements.lua
    src/lua/framework/15_animator.lua
    src/lua/framework/16_record_field_access.lua
    src/lua/framework/17_alpha_drawing.lua
    src/lua/framework/18_draw_order.lua
    src/lua/framework/19_picture_trees.lua
    src/lua/framework/20_overlay_copies.lua
    src/lua/framework/21_overlay_combiner.lua
    src/lua/framework/22_integer_grid.lua
    src/lua/framework/23_interface_kinds.lua
    src/lua/framework/24_transformer_clip.lua
    src/lua/framework/25_hotspots_and_kinds.lua
    src/lua/framework/26_mouse_hub.lua
    src/lua/framework/27_record_keys.lua
    src/lua/framework/28_keys_held.lua
    src/lua/framework/29_film_frame_rate.lua
    src/lua/framework/30_film_frame_step.lua
    src/lua/framework/31_record_frame.lua
    src/lua/framework/32_sound_groups.lua
    src/lua/framework/33_inventory.lua
    src/lua/framework/34_game_diags.lua
    src/lua/framework/35_game_fields.lua
    src/lua/framework/36_cheat_menu_scripts.lua
    src/lua/framework/37_scene_gc_throttle.lua
    src/lua/framework/38_point_rounding.lua
    src/lua/framework/39_system_scene_values.lua
    src/lua/framework/40_saving_streams_and_brain.lua
    src/lua/framework/41_startup.lua
    src/lua/framework/42_new_game.lua
    src/lua/framework/43_game_save_load_leave.lua
    src/lua/framework/44_frame_overrides.lua
    src/lua/framework/45_each_frame.lua
    src/lua/framework/46_hub_upkeep.lua)
set(KROL_FRAMEWORK_HEX "${KROL_JOINED_HEX}")
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "char(0x\\1)," KROL_FRAMEWORK_BYTES "${KROL_FRAMEWORK_HEX}")
configure_file(src/lua/framework.cpp.in ${CMAKE_CURRENT_BINARY_DIR}/framework.cpp @ONLY)
# Box2D 2.0.1 (zlib license; see third_party/box2d/License.txt and README.md there), for the physics the later Lua
# games ask for (DD-023). Built as its author published it, but for the changes marked in its files.
file(GLOB_RECURSE KROL_BOX2D_SOURCES third_party/box2d/Source/*.cpp)
add_library(krolbox2d STATIC ${KROL_BOX2D_SOURCES})
target_include_directories(krolbox2d PUBLIC third_party/box2d/Include)
target_compile_options(krolbox2d PRIVATE "$<IF:$<CXX_COMPILER_ID:MSVC>,/w,-w;-ffp-contract=off>")
target_link_libraries(krolbox2d PUBLIC krolfdlibm)
# The fingerprints of the released games' compiled scripts (data/script-fingerprints.txt, see src/lua/script_check.h),
# put into the program as bytes when the build is configured.
file(STRINGS data/script-fingerprints.txt KROL_SCRIPT_FINGERPRINT_LINES REGEX "^[0-9a-f]+$")
string(JOIN "" KROL_SCRIPT_FINGERPRINTS_HEX ${KROL_SCRIPT_FINGERPRINT_LINES})
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," KROL_SCRIPT_FINGERPRINT_BYTES "${KROL_SCRIPT_FINGERPRINTS_HEX}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS data/script-fingerprints.txt)
configure_file(src/lua/script_fingerprints.cpp.in ${CMAKE_CURRENT_BINARY_DIR}/script_fingerprints.cpp @ONLY)
add_library(krolluagame STATIC src/lua/luagame.cpp src/lua/luagame_api.cpp src/lua/lua_snapshot.cpp src/lua/features.cpp src/lua/physics.cpp src/lua/script_check.cpp ${CMAKE_CURRENT_BINARY_DIR}/script_fingerprints.cpp ${CMAKE_CURRENT_BINARY_DIR}/prelude.cpp ${CMAKE_CURRENT_BINARY_DIR}/framework.cpp)
target_link_libraries(krolluagame PUBLIC krolcore krollualib krolbox2d)
target_compile_options(krolluagame PRIVATE ${KROL_WARNINGS} ${KROL_SAME_MATH})
endif()

# NEO (src/neo): its engine, and its runtime's Lua (src/neo/runtime/, in parts, joined as the prelude is; part 90 is
# the test aids, only in a build for tests).
if(KROL_NEO)
set(KROL_NEO_PARTS
    src/neo/runtime/01_preface.lua
    src/neo/runtime/02_state_and_definitions.lua
    src/neo/runtime/03_sketch.lua
    src/neo/runtime/04_targets_and_scenes.lua
    src/neo/runtime/04_layers.lua
    src/neo/runtime/05_items_and_sounds.lua
    src/neo/runtime/06_captions_and_conversations.lua
    src/neo/runtime/07_journal_timers_clock.lua
    src/neo/runtime/08_puzzles.lua
    src/neo/runtime/08_puzzle_kinds.lua
    src/neo/runtime/09_countdown_endings_saves.lua
    src/neo/runtime/10_interface_and_frame.lua
    src/neo/runtime/11_difficulty_and_accessibility.lua
    # (The puzzle kit: its contract, the base, the presets and the base's additions.)
    src/neo/runtime/12_kit_contract.lua
    src/neo/runtime/13_kit_values.lua
    src/neo/runtime/14_kit_structures.lua
    src/neo/runtime/15_kit_takes.lua
    src/neo/runtime/16_kit_effects.lua
    src/neo/runtime/17_kit_rules.lua
    src/neo/runtime/18_kit_runners.lua
    src/neo/runtime/19_kit_services.lua
    src/neo/runtime/20_preset_classic.lua
    src/neo/runtime/21_preset_locks.lua
    src/neo/runtime/22_preset_sequence.lua
    src/neo/runtime/23_preset_arrange.lua
    src/neo/runtime/24_preset_pieces.lua
    src/neo/runtime/25_preset_sliding.lua
    src/neo/runtime/26_preset_networks.lua
    src/neo/runtime/27_preset_logic.lua
    src/neo/runtime/28_preset_text.lua
    src/neo/runtime/29_preset_match.lua
    src/neo/runtime/30_preset_dexterity.lua
    src/neo/runtime/31_preset_mazes.lua
    src/neo/runtime/32_preset_tables.lua
    src/neo/runtime/33_preset_ball.lua
    src/neo/runtime/34_preset_terminal.lua
    src/neo/runtime/35_preset_hacking.lua
    src/neo/runtime/40_kit_arcade.lua
    src/neo/runtime/41_kit_physics.lua
    src/neo/runtime/42_kit_tables.lua
    src/neo/runtime/43_kit_media.lua
    src/neo/runtime/44_kit_trace.lua
    src/neo/runtime/45_kit_scenegraph.lua
    src/neo/runtime/46_kit_generators.lua
    src/neo/runtime/47_kit_combine.lua
    # (Releases: versions in saves and their upgrades, the credits, achievements.)
    src/neo/runtime/52_versions_and_credits.lua
    # (Languages, line ids, recorded voices and caption timing.)
    src/neo/runtime/53_languages_and_voices.lua
    # (Cutscenes, and where people are by the clock.)
    src/neo/runtime/54_cutscenes_and_schedules.lua
    # (Knowledge and documents.)
    src/neo/runtime/55_knowledge_and_documents.lua
    # (Panoramas and 3D models.)
    src/neo/runtime/56_panoramas_and_models.lua
)
# (The authoring aids' parts, only in an authoring build, KROL_AUTHORING.)
set(KROL_NEO_AUTHORING_PARTS
    src/neo/runtime/50_authoring_debug.lua
    src/neo/runtime/51_authoring_solver.lua
)
if(KROL_AUTHORING)
    list(APPEND KROL_NEO_PARTS ${KROL_NEO_AUTHORING_PARTS})
endif()
if(KROL_TEST_TOOLS)
    list(APPEND KROL_NEO_PARTS src/neo/runtime/90_test_aids.lua)
endif()
krol_join_parts(neoruntime ${KROL_NEO_PARTS})
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "char(0x\\1)," KROL_NEO_RUNTIME_BYTES "${KROL_JOINED_HEX}")
# (The parts' file names in order, "|" between them: a build for tests may read the parts from folders instead.)
set(KROL_NEO_PART_NAMES "")
foreach(part IN LISTS KROL_NEO_PARTS)
    get_filename_component(part_name ${part} NAME)
    list(APPEND KROL_NEO_PART_NAMES ${part_name})
endforeach()
list(JOIN KROL_NEO_PART_NAMES "|" KROL_NEO_PART_NAMES)
configure_file(src/neo/runtime.cpp.in ${CMAKE_CURRENT_BINARY_DIR}/neoruntime.cpp @ONLY)
# (The kit's physics for puzzle parts is the same Box2D the emulation builds above, DD-023; NEO alone builds it here.)
if(NOT TARGET krolbox2d)
    file(GLOB_RECURSE KROL_BOX2D_SOURCES third_party/box2d/Source/*.cpp)
    add_library(krolbox2d STATIC ${KROL_BOX2D_SOURCES})
    target_include_directories(krolbox2d PUBLIC third_party/box2d/Include)
    target_compile_options(krolbox2d PRIVATE "$<IF:$<CXX_COMPILER_ID:MSVC>,/w,-w;-ffp-contract=off>")
    target_link_libraries(krolbox2d PUBLIC krolfdlibm)
endif()
add_library(krolneogame STATIC src/neo/neogame.cpp src/neo/babble.cpp src/neo/files.cpp src/neo/mediaparts.cpp src/neo/models.cpp src/neo/panoramas.cpp src/neo/physics.cpp ${CMAKE_CURRENT_BINARY_DIR}/neoruntime.cpp)
target_link_libraries(krolneogame PUBLIC krolcore krollualib krolbox2d)
# (A NEO game's own fonts are checked by OTS before use: src/neo/fontcheck.h, third_party/ots/ots.cmake.)
include(${CMAKE_CURRENT_SOURCE_DIR}/third_party/ots/ots.cmake)
target_sources(krolneogame PRIVATE src/neo/fontcheck.cpp)
target_link_libraries(krolneogame PRIVATE krolots)
target_compile_options(krolneogame PRIVATE ${KROL_WARNINGS} ${KROL_SAME_MATH})
if(KROL_AUTHORING)
    target_compile_definitions(krolneogame PUBLIC KROL_AUTHORING=1)
endif()
endif()

# Opening a game, the same in every client (src/client/opening.h): with whichever engines the flavor has.
add_library(krolclient STATIC src/client/opening.cpp)
target_compile_options(krolclient PRIVATE ${KROL_WARNINGS})
if(KROL_EMULATION)
    target_link_libraries(krolclient PUBLIC krolluagame)
endif()
if(KROL_NEO)
    target_link_libraries(krolclient PUBLIC krolneogame)
endif()
target_link_libraries(krolclient PUBLIC krolcore)

# The command-line test tools, only in a build for tests (KROL_TEST_TOOLS).
if(KROL_TEST_TOOLS AND KROL_EMULATION)
    foreach(tool krolassets kroltouch krolreplies)
        add_executable(${tool} tools/${tool}.cpp)
        target_link_libraries(${tool} PRIVATE krolcore)
    endforeach()
    add_executable(krolrun tools/krolrun.cpp)
    target_link_libraries(krolrun PRIVATE krolcore)
    add_executable(krollua tools/krollua.cpp)
    target_link_libraries(krollua PRIVATE krolluagame krolclient)
    target_include_directories(krollua PRIVATE src)
endif()
# (NEO's test tool: a NEO game run unseen with a script of clicks; see tools/krolneo.cpp.)
if(KROL_TEST_TOOLS AND KROL_NEO)
    add_executable(krolneo tools/krolneo.cpp)
    target_link_libraries(krolneo PRIVATE krolneogame)
    target_include_directories(krolneo PRIVATE src)
endif()
