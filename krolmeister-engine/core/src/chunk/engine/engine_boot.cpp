// Part of the Krolmeister Project (2019-2026).
// Boot loading: Engine::loadBoot, readBar, readTextBox, loadCharacterLooks.
// Split from engine.cpp for navigability; shares engine_internal.h with it.

#include "engine_internal.h"

#include <tuple>
#include <sstream>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "../records/records.h"
#include "../../game/leftover.h"

namespace krol::game {

// ── the boot file ────────────────────────────────────────────────────────

void Engine::loadBoot() {
    readFeaturesAndRecordTypes();
    std::vector<Chunk> chunks = parseChunks(resources_.data("boot"));
    addCharacterLookChunks(chunks);
    const Chunk* summary = findChunk(chunks, "BSUM");
    const Chunk* view = findChunk(chunks, "VIEW");
    if (!summary || !view) throw Error("The game's boot data is missing its summary.");
    readEffectHintsMapAndTables(chunks, summary);
    readStartupScreensAndVersionBox(chunks, summary);
    if (has(Feature::panelSummary)) {
        readPanelSummary(summary);
    } else if (summary->data.size() == kTitleStringsSummarySize || has(Feature::summaryWithStartFields)) {
        readSummaryStartFields(summary);
    } else {
        readSummaryFileNames(summary);
    }
    boot_.title = package_->info().title;
    readViewBarAndPointerPicture(chunks, view);
    readInventoryChunk(chunks, summary);
    if (const Chunk* pointers = findChunk(chunks, "CURS")) loadPointers(pointers->data);
    readItemSound(chunks);
    readFrameButtonsAndClock(chunks, summary);
    readPutBackSound(chunks);
    readCalList(chunks);
    readMusicPlaces(chunks);
    readTaskListLook(chunks);
    readResources(findChunk(chunks, "UIRC"));
    readTextBoxes(chunks, summary);
    // (Game V01: its menu, help, credits, set-up and save screens (MENU, MSND, HELP, CRED, SET, LOAD) name their
    // pictures in 10 bytes, as its records do; their layouts, are game 1's but for the credits'
    // seven pictures, the set-up's four boxes and the slots' file name; see loadScreens and loadLoadSave.)
    loadScreens(chunks);
    loadNotebook(chunks);
    loadLoadSave(chunks);
    if (!saves_) setSaveStore(nullptr);
    readPhoneAndCamera(chunks);
    readSoundKindsPointersAndIcons();
    loadDefaultSettings();
    loadFrameAndObjectPictures(chunks, summary);
    if (has(Feature::panelInterface)) {
        // (game 16 draws at 800 by 600, its interface in panels: see loadPanels. Its replies
        // are in the data.)
        loadPanels();
        if (has(Feature::panelsKeptAsRead)) panelsAsRead_ = panels_.all();
    } else {
        loadFontsAndReplyLogic(chunks, summary);
    }
    addBootTexts();
}

// The package's engine, game, features, layouts, record types, record units and puzzles.
void Engine::readFeaturesAndRecordTypes() {
    // Which record type means which mechanic comes from the package, never from here (DD-013).
    const Json& manifest = package_->manifest();
    // (A package that names no engine, only the version of one, is to be made
    // again.)
    const std::string engine = manifest["engine"]["name"].str();
    if (engine.empty() && !manifest["engine"]["version"].isNull()) {
        throw Error("This package was made with an older krolmeister-package and does not say how to run the game. Make "
                    "the package again with the current one.");
    }
    gameCode_ = manifest["game"]["canonical"].str();
    // The game's features and layouts, as the package lists them.
    std::vector<std::string> listed;
    for (const Json& n : manifest["features"].array) listed.push_back(n.str());
    std::vector<std::pair<std::string, std::string>> layouts;
    for (const auto& [n, value] : manifest["layouts"].object) {
        layouts.emplace_back(n, value.type == Json::Type::Number ? std::to_string(int(value.integer(0))) : value.str());
    }
    features_ = Features::fromNames(listed, layouts);
    resources_.exactNames(has(Feature::exactResourceNames));
    // (Games 3 to 5: each scene frame is unpacked into a buffer fresh from the heap, so a
    // frame that unpacks short leaves leftover memory: pixels, so by DD-031 leftover.h's 16-bit
    // color for the films, kColor555 (magenta).)
    resources_.setShortFramePixel(has(Feature::shortFrameLeftover) ? int32_t(leftover::kColor555) : -1);
    const Json& names = manifest["records"];
    for (const auto& [key, value] : names.object) {
        const int type = std::atoi(key.c_str());
        if (type >= 0 && type < 256) mechanics_[size_t(type)] = value.str();
    }
    // (Games 1 and 2: the smaller units their records are read in, as the package gives them.)
    recordUnits_ = RecordUnits{};
    if (const Json& units = manifest["record_units"]; units.type == Json::Type::Object) {
        recordUnits_.name = uint8_t(units["name"].integer(33));
        recordUnits_.sceneChange = uint8_t(units["scene_change"].integer(20));
        recordUnits_.condition = uint8_t(units["condition"].integer(16));
        recordUnits_.sound = uint8_t(units["sound"].integer(49));
    }
    for (const auto& [name, info] : manifest["puzzles"].object) {
        PuzzleInfo p;
        p.solvedAt = int32_t(info["solved_at"].integer(-1));
        p.exitAt = int32_t(info["exit_at"].integer(-1));
        puzzles_[name] = p;
    }
    // (The Christensen engine's games have no records: their scenes are defined by scripts.)
    if (names.object.empty() && engine != "christensen") {
        const std::string why = manifest["engine_note"].str();
        throw Error(why.empty() ? "This package was made with an older krolmeister-package and does not say how to run "
                                  "the game. Make the package again with the current one."
                                : "This game cannot be run yet: " + why + ".");
    }
}

// The list of playing characters (PCUI) and the first character's own boot chunks, added to the boot file's.
void Engine::addCharacterLookChunks(std::vector<Chunk>& chunks) {
    // (game 15 keeps the bar and the interface's panels in a file of each playing character's own,
    // named in the boot file's list of characters: the first character's default look is read beside the boot file,
    // as if its chunks were the boot file's. In games 15 and 16: a byte naming the character a
    // new game is played with (0, the first, in both games' data; Krolmeister begins with the first), the count, and
    // each character's place in the original's table of ten, name, default look and "one played" flag.)
    if (!findChunk(chunks, "TASK")) {
        if (const Chunk* players = findChunk(chunks, "PCUI")) {
            In pi(players->data);
            // (game 17 names first the character played as the game begins ("Tutor"), and gives each character a name
            // of its own before its two looks, with no slot byte.)
            if (has(Feature::characterBootFiles)) boot_.firstPlayer = pi.name();
            else pi.skip(1);
            // (game 16 names the interface's main panel file ("UI_Main") before the list.)
            if (has(Feature::characterListNamesMainPanel)) boot_.panelMain = pi.name();
            const uint16_t count = pi.u16();
            const size_t each = has(Feature::characterBootFiles) ? 33 + 33 + 33 + 2 : 1 + 33 + 33 + 2;
            for (uint16_t i = 0; i < count && pi.remaining() >= each; ++i) {
                PlayerLook look;
                if (has(Feature::characterBootFiles)) look.character = pi.name();
                else look.slot = pi.u8();
                look.name = pi.name();
                look.defaultLook = pi.name();
                look.id = pi.u16();
                boot_.players.push_back(look);
            }
            // (game 17, as the original's player switch reads it: a look's PUIH holds its title, its swatch, the
            // scene run as the character is taken on, the scene run as it is left, and its text panel.)
            if (has(Feature::characterBootFiles)) {
                for (PlayerLook& look : boot_.players) {
                    const std::string file = look.defaultLook + "_BOOT";
                    if (!resources_.has(file)) continue;
                    look.bootFile = true;
                    if (const std::vector<Chunk> own = parseChunks(resources_.data(file));
                        const Chunk* head = findChunk(own, "PUIH")) {
                        look.head = true;
                        if (head->data.size() < 4 * 33) continue;
                        In h(head->data);
                        h.skip(33 + 33);  // (no byte before them, as game 16 has)
                        look.onBecome = h.name();
                        look.onLeave = h.name();
                        if (h.remaining() >= 33) look.textFile = h.name();
                    }
                }
            }
            if (!boot_.players.empty()) {
                const std::string ui = boot_.players.front().defaultLook + "_BOOT";
                if (resources_.has(ui)) {
                    for (Chunk& c : parseChunks(resources_.data(ui))) chunks.push_back(std::move(c));
                }
            }
        }
    }
}

// The special effect (SPEC), the press time, the hints (HINT), the map (MAP), GLOB, BUOK and the tables (TABL, RCPR, RCLB).
void Engine::readEffectHintsMapAndTables(const std::vector<Chunk>& chunks, const Chunk* summary) {
    // (Games 3 to 5: every puzzle's way out shows kind 3 in game 3 (its pointer table
    // has eight kinds a row) and 9 in games 4 and 5. Game 3 is told as the packager tells it: its boot has no PLGO.)
    exitsShowKind3_ = has(Feature::exitKindByPartnerLogo) && !findChunk(chunks, "PLGO");
    // (Games 2 to 9: the special effect's numbers are
    // the boot's SPEC chunk: fade steps (a byte), the ms between them (a word) and the cross-fade's steps (a byte).)
    if (const Chunk* spec = findChunk(chunks, "SPEC"); spec && spec->data.size() >= 4 && has(Feature::effectChunk)) {
        boot_.fadeSteps = spec->data[0];
        boot_.fadeStepMs = uint16_t(spec->data[1] | (spec->data[2] << 8));
        boot_.crossFadeSteps = spec->data[3];
    }
    // (Games 1 and 2: how long the help page's and the save screen's buttons
    // show pressed before they act, a word of the summary, at 495 in game 1's and 553 in game 2's; game V01's
    // at 484, for its menu's buttons too.)
    if (const size_t at = size_t(layout(Layout::pressTimeAt)); at != 0) {
        if (summary->data.size() >= at + 2) boot_.pressMs = uint16_t(summary->data[at] | (summary->data[at + 1] << 8));
        // (Games 1 and 2: the conversation film's clock byte at 505 (game 2: 563); see
        // BootData::convoFilmByClock.)
        const size_t clockAt = size_t(layout(Layout::talkClockAt));
        boot_.convoFilmByClock = clockAt != 0 && summary->data.size() > clockAt && summary->data[clockAt] != 0;
    }
    // (Games 1 and 2: a new game's hints left at each difficulty, a byte each
    // from HINT. Game 2 keeps them in its saved game too, but its only reader, the hint system (160), has no record in
    // its data.)
    if (const Chunk* hint = findChunk(chunks, "HINT"); hint && hint->data.size() >= 3 && has(Feature::hintsAtStartChunk)) {
        for (size_t i = 0; i < 3; ++i) boot_.hintsAtStart[i] = hint->data[i];
    }
    // (Game 1: the map screen's MAP chunk, copied whole as game 1 copies it. Game 2
    // copies its MAP chunk (game 1's form) too but has no map screen: of it only the day sound's
    // channel is read, by the scenes' sound stop behind a mark it never sets (see changeScene), a word copied
    // and read nowhere, and the places' access words, written by 63, which no record of its data has.)
    boot_.mapChunk.clear();
    if (const Chunk* map = findChunk(chunks, "MAP"); map && has(Feature::mapScreenChunk) && map->data.size() >= 494) boot_.mapChunk = map->data;
    boot_.globSound.clear();
    boot_.okSound.clear();
    // (Game 2: GLOB's sound is its clock's click, on GLOB's own channel; see clickClock.)
    if (const Chunk* glob = findChunk(chunks, "GLOB"); glob && has(Feature::bootGlobSound)) boot_.globSound = glob->data;
    if (const Chunk* ok = findChunk(chunks, "BUOK"); ok && has(Feature::bootOkSound)) boot_.okSound = ok->data;
    // (Game 6: the boot's TABL chunk is kept whole, the table-index records' table. Games 3 and
    // 6: the raycast maze's RCPR and RCLB chunks, copied whole into the maze's objects as games 3 and 6 do.)
    boot_.puzzleTable.clear();
    boot_.raycastView.clear();
    boot_.raycastThemes.clear();
    if (const Chunk* table = findChunk(chunks, "TABL"); table && has(Feature::puzzleTableChunk)) boot_.puzzleTable = table->data;
    if (const Chunk* view = findChunk(chunks, "RCPR")) boot_.raycastView = view->data;
    if (const Chunk* themes = findChunk(chunks, "RCLB")) boot_.raycastThemes = themes->data;
}

// The cheat file (LOAD), the start-up screens (PLGO, LG0, LG1) and the version box with its quotes (QUOT).
void Engine::readStartupScreensAndVersionBox(const std::vector<Chunk>& chunks, const Chunk* summary) {
    // (Games 1 to 17, the makers' developer mode: the game's
    // number, from the package; the cheat file, the save folder's file named by the boot's LOAD chunk, its name and
    // its ending ten letters each (games 1 and 2 at 30 and 40, 3 to 7 at 53 and 63, 8 to 15 at 679 and 689); the
    // start-up screens: the partner's logo (games 3 to 15: PLGO's picture and film; game 3 has no PLGO, an empty
    // screen), the company's logo (games 1 to 15: LG0's picture, 10 letters in games 1 and 2) and games 16's and 17's
    // two logos (LG0's picture and film, LG1's picture).)
    const auto word = [](const Chunk* c, size_t at, size_t most) {
        std::string out;
        for (size_t i = at; c && i < c->data.size() && i < at + most && c->data[i] != 0; ++i) out += char(c->data[i]);
        return out;
    };
    const Chunk* load = findChunk(chunks, "LOAD");
    // (Game V01: the cheat file's name at 26 and its ending at 36.)
    const size_t at = size_t(layout(Layout::cheatFileNameAt));
    if (has(Feature::cheatFile)) {
        const std::string name = word(load, at, 10), ending = word(load, at + 10, 10);
        if (!name.empty()) cheatFile_ = ending.empty() ? name : name + "." + ending;
    }
    const Chunk* partner = findChunk(chunks, "PLGO");
    const Chunk* logo = findChunk(chunks, "LG0");
    startupSteps_.clear();
    // (The picture's and the film's point: the chunk's words at 70 (x) and 72 (y), then its
    // sound's description at 74 (name, channel, six bytes, loops, volume), "NO SOUND" for none; game 16's LG chunks
    // two words later, x at 74, y at 76 and the sound at 78 (its splash). The sound is
    // begun with the film's first frame, only when there is a film; in games 3 to 15 the logo ends only once it has
    // ended too, in 16 it is not waited for. Game 17's sound is left as it was, not played.)
    const auto place = [this](StartupStep& step, const Chunk* c) {
        const size_t at = size_t(layout(Layout::logoPlaceAt));
        if (!c || c->data.size() < at + 4) return;
        step.placed = true;
        step.x = int16_t(c->data[at] | (c->data[at + 1] << 8));
        step.y = int16_t(c->data[at + 2] | (c->data[at + 3] << 8));
        if (has(Feature::startupSoundUnplayed) || step.film.empty() || c->data.size() < at + 4 + 47) return;
        In sound(c->data.data() + at + 4, 47);
        step.sound = sound.name();
        step.soundChannel = sound.u16();
        sound.skip(6);
        step.soundLoops = sound.u32();
        step.soundVolume = sound.u16();
        if (lowerAscii(step.sound) == "no sound") step.sound.clear();
        step.waitsForSound = has(Feature::startupWaitsForSound);
    };
    // (Game V01, in its logo sequence: one logo, LG0's picture (a 10-letter name), held until the
    // left button is down or its time is up, the keys then read: V with D, V with C (see tickStartup).)
    if (has(Feature::logoSequenceOneLogo)) {
        StartupStep company;
        company.picture = word(logo, 0, 10);
        company.company = true;
        company.keys = true;
        startupSteps_.push_back(company);
    }
    if (has(Feature::companyLogo)) {
        if (has(Feature::partnerLogo)) {
            StartupStep step;
            step.picture = word(partner, 0, 33);
            step.film = word(partner, 33, 33);
            step.keys = true;
            place(step, partner);
            startupSteps_.push_back(step);
        }
        StartupStep company;
        company.picture = word(logo, 0, size_t(layout(Layout::logoNameLength)));
        company.company = true;
        company.keys = has(Feature::companyLogoKeys);
        startupSteps_.push_back(company);
    } else if (has(Feature::twoLogos)) {
        // (Each LG chunk's step reads the keys at its end, LG0's too, and ends on a click.)
        StartupStep first;
        first.picture = word(logo, 0, 33);
        first.film = word(logo, 33, 33);
        first.keys = first.click = true;
        place(first, logo);
        startupSteps_.push_back(first);
        StartupStep second;
        const Chunk* next = findChunk(chunks, "LG1");
        second.picture = word(next, 0, 33);
        second.film = word(next, 33, 33);
        second.keys = second.click = true;
        place(second, next);
        startupSteps_.push_back(second);
    }
    // (Ctrl+V's version box, games 1 to 15: the summary's
    // three title lines of 30 bytes from its start; five summary words in a row, each game's own place: the font
    // the box is written in, the quotes' font, how long either stays, and the makers' figures' x and y; the word
    // just before them the figures' font. The quotes a win brings are the boot's QUOT chunk, which the games copy
    // whole: three lines of 60 bytes each, 32 quotes in game 1 and 20 in the others.)
    boot_.versionTitles = {};
    boot_.versionFont = boot_.quoteFont = 0;
    boot_.versionMs = 0;
    boot_.quotes.clear();
    const size_t fontAt = size_t(layout(Layout::versionFontAt));
    if (fontAt != 0 && summary->data.size() >= fontAt + 10) {
        const auto at = [&](size_t k) { return int16_t(summary->data[k] | (summary->data[k + 1] << 8)); };
        for (size_t i = 0; i < 3; ++i) boot_.versionTitles[i] = word(summary, i * 30, 30);
        boot_.figuresFont = at(fontAt - 2);
        boot_.versionFont = uint16_t(at(fontAt));
        boot_.quoteFont = uint16_t(at(fontAt + 2));
        boot_.versionMs = uint32_t(std::max<int16_t>(at(fontAt + 4), 0));
        boot_.figuresX = at(fontAt + 6);
        boot_.figuresY = at(fontAt + 8);
        const Chunk* quotes = findChunk(chunks, "QUOT");
        const size_t count = size_t(layout(Layout::quoteCount));
        for (size_t q = 0; quotes && q < count; ++q) {
            boot_.quotes.push_back({word(quotes, q * 180, 60), word(quotes, q * 180 + 60, 60), word(quotes, q * 180 + 120, 60)});
        }
    }
    // (Game V01: the figures' font at 458, the version box's font at 460 (its quotes are
    // written in it too: there is no quotes' font word), how long the box stays at 462, the figures' x and y at 464
    // and 466; the three title lines as game 1's; the quotes the QUOT chunk's, 32 of three 60-byte lines.)
    if (has(Feature::bootSummaryWithPalette) && summary->data.size() >= 468) {
        const auto at = [&](size_t k) { return int16_t(summary->data[k] | (summary->data[k + 1] << 8)); };
        for (size_t i = 0; i < 3; ++i) boot_.versionTitles[i] = word(summary, i * 30, 30);
        boot_.figuresFont = at(458);
        boot_.versionFont = boot_.quoteFont = uint16_t(at(460));
        boot_.versionMs = uint32_t(std::max<int16_t>(at(462), 0));
        boot_.figuresX = at(464);
        boot_.figuresY = at(466);
        const Chunk* quotes = findChunk(chunks, "QUOT");
        for (size_t q = 0; quotes && (q + 1) * 180 <= quotes->data.size(); ++q) {
            boot_.quotes.push_back({word(quotes, q * 180, 60), word(quotes, q * 180 + 60, 60), word(quotes, q * 180 + 120, 60)});
        }
    }
    // (Game V01: the version box's last line is written with the summary's words at 90,
    // 92 and 94; see buildLineText. Game 1: the same three words give its line's version, not
    // the original's version resource.)
    if (has(Feature::summaryBuildWords) && summary->data.size() >= 96) {
        for (size_t k = 0; k < 3; ++k) {
            boot_.versionNumbers[k] = int16_t(summary->data[90 + 2 * k] | (summary->data[91 + 2 * k] << 8));
        }
    }
}

// The summary (BSUM) of the games whose interface is in panels.
void Engine::readPanelSummary(const Chunk* summary) {
    // Game 16's summary (665 bytes), as in the original, which copies it whole and reads
    // its fields where they are used: the four file names; the first scene and frame; the start time; the day
    // value, end-of-day flag and hour, and waking hour; the "more" scene; the studio's web address; the
    // screen's edges where the pointer turns the view; and the length of a minute. The text box and the
    // inventory are the interface panels' now. (Between the edges and the minute's length lie the button delay and
    // the day's span.)
    // (Game 17's (686 bytes): its title's field four bytes shorter, a fifth file name after the flags' (the
    // inventory's), and its debug field four bytes shorter; read at those places, the same fields hold the same
    // values as game 16's.)
    // (Game 18's (575 bytes): game 17's without the two titles, the byte after them and the player's name, its
    // bytes 60 to 170; the rest is game 17's, 111 bytes nearer the start.)
    const bool hasInventoryFile = has(Feature::summaryInventoryFile);
    const bool noTitles = has(Feature::summaryWithoutTitles);
    In in(summary->data);
    in.skip(noTitles ? 60 : hasInventoryFile ? 171 : 175);
    boot_.conversationTexts = in.name();
    boot_.autotext = in.name();
    boot_.fontFile = in.name();
    boot_.flagsFile = in.name();
    if (hasInventoryFile) boot_.inventoryFile = in.name();
    boot_.firstScene.scene = in.u16();
    boot_.firstScene.frame = in.u16();
    const uint16_t startHours = in.u16();
    const uint16_t startMinutes = in.u16();
    boot_.startMinutes = uint32_t(startHours) * 60 + startMinutes;
    boot_.valueConditions = true;
    boot_.fontsWithAt = true;
    boot_.dayValue = in.u8();
    boot_.endOfDayFlag = in.s16();
    boot_.endOfDayHour = in.u16();
    boot_.wakeHour = in.u16();
    boot_.moreScene.scene = in.u16();
    in.skip(256);  // the studio's web address
    boot_.horizontalEdge = in.u16();
    boot_.verticalEdge = in.u16();
    In at(summary->data);
    at.skip(noTitles ? 522 : hasInventoryFile ? 633 : 608);
    boot_.minuteLengthMs = uint32_t(std::max<int16_t>(at.s16(), 1));
    at.skip(2);  // (the button delay, by its place)
    boot_.dayStartMinutes = at.u16();
    boot_.dayEndMinutes = at.u16();
    at.skip(1);
    boot_.slowMoveMs = uint32_t(std::max<int16_t>(at.s16(), 1));
    // (Games 16, 17 and 18: the view turns a frame every 500 ms, a constant of the
    // background's own step (see Engine::stepBackgroundTurn); no summary word is read for it.)
    if (backgroundTurns()) boot_.slowMoveMs = 500;
    const size_t figuresAt = noTitles ? 502 : hasInventoryFile ? 613 : 584;
    if (summary->data.size() >= figuresAt + 10) {
        // (Game 18's makers' figures, in the summary it keeps whole: the font at byte 502, the
        // place on the screen at 508 and 510. Game 16's: the font at 584,
        // the place at 590 and 592. Game 17's, in the summary it keeps whole: the font at 613, the
        // place at 619 and 621.)
        In fig(summary->data);
        fig.skip(figuresAt);
        boot_.figuresFont = fig.s16();
        fig.skip(4);
        boot_.figuresX = fig.s16();
        boot_.figuresY = fig.s16();
    }
}

// The summary (BSUM) with the title strings first, or with its start fields at the layout's place.
void Engine::readSummaryStartFields(const Chunk* summary) {
    // Games 3 to 5: three 30-byte title strings first, not the names game 11's layout (below) has at offset 155.
    // (Games 3 to 5: the first scene, its frame and vertical offset are the words at 157, 159 and 161; the start time
    // the hours at 163 and the minutes at 165. Scene 0 and 8:00 in game 3's data, scene 0 and 10:00 in games 4's and
    // 5's.)
    // (Games 1 and 2, which copy the summary whole (520 and 578 bytes): game 2
    // reads the same five words at the same places (scene 0, 8:00); game 1 has six bytes more before them, at 163, 165,
    // 167, 169 and 171 (scene 5, 8:00).)
    // (Game V01, which keeps its 509-byte summary whole as game 1's does: the new game
    // takes the first scene from the word at 113; a palette name (10 bytes) follows; then the index into
    // the scene's palette list at 125, the frame at 127, the vertical offset at 129, the hours at 131
    // and the minutes at 133.)
    In first(summary->data);
    first.skip(size_t(layout(Layout::firstSceneAt)));
    boot_.firstScene.scene = first.u16();
    if (has(Feature::bootSummaryWithPalette)) {
        first.skip(10);
        boot_.firstPalette = first.u16();
    }
    boot_.firstScene.frame = first.u16();
    boot_.firstScene.verticalOffset = first.u16();
    const uint16_t startHours = first.u16();
    const uint16_t startMinutes = first.u16();
    boot_.startMinutes = uint32_t(startHours) * 60 + startMinutes;
    if (const size_t least = size_t(layout(Layout::wholeSummaryLeast)); least != 0 && summary->data.size() >= least) {
        // (Games V01, 1 and 2, which keep the summary whole, each field where the original uses it: the text box's
        // rectangle (the text box surface's place) at 342 (game 1: 356; game 2: 366); the frame's menu button at 406
        // and its help button 16 on, edges in (420; 430: see Engine::framePress); the edges where the pointer turns
        // the view, across then down, at 452 and 454 (461 and 463; 519 and 521); the length of a minute, which the new
        // game and each minute's step add to the clock, at 482 (493; 551); and the turning times: a byte at 486 (497;
        // 555) that, when not 0, has every scene load put the summary's two times after it in place of the scene's
        // own, the first of them the view's turning time and the second the fast one (Ctrl and an arrow key). A 0
        // there leaves each scene's own times; neither game 1's nor game 2's summary has one. V01's inventory box is
        // at 358 (read below).)
        const auto word16 = [&](size_t at) { return int16_t(summary->data[at] | (summary->data[at + 1] << 8)); };
        const auto rectAt = [&](size_t at) {
            In r(summary->data);
            r.skip(at);
            return r.rect();
        };
        boot_.textbox = rectAt(size_t(layout(Layout::summaryTextBoxAt)));
        const size_t buttonsAt = size_t(layout(Layout::frameButtonsAt));
        boot_.frameMenu = rectAt(buttonsAt);
        boot_.frameHelp = rectAt(buttonsAt + 16);
        const size_t edgesAt = size_t(layout(Layout::viewEdgesAt));
        boot_.horizontalEdge = uint16_t(word16(edgesAt));
        boot_.verticalEdge = uint16_t(word16(edgesAt + 2));
        boot_.minuteLengthMs = uint32_t(std::max<int16_t>(word16(size_t(layout(Layout::minuteLengthAt))), 1));
        const size_t turnAt = size_t(layout(Layout::turnTimesAt));
        if (summary->data[turnAt] != 0) {
            boot_.slowMoveMs = uint32_t(std::max<int16_t>(word16(turnAt + 1), 1));
            boot_.fastMoveWord = word16(turnAt + 3);  // (the second, the fast time: see Engine::stepArrowKeys)
        }
        if (has(Feature::bootSummaryWithPalette)) {
            // (Game V01: the key color index at 440, which the films' and pictures' surfaces are keyed by, and the
            // screen color index at 442, which the logo screen and a palette change of way 1 fill the screen with.)
            boot_.keyColorIndex = uint8_t(word16(440));
            boot_.screenColorIndex = uint8_t(word16(442));
        } else if (has(Feature::frameButtonLooksInSummary)) {
            // (Game 1: the frame's buttons' pressed looks taken from the objects' picture at 388 and 404. In its hover
            // and click, the frame's map button is the summary's rectangle at 340, both edges in (the MAP chunk's place
            // for its lit look holds the same); see Engine::mapButtonRect.)
            boot_.frameMenuDown = rectAt(388);
            boot_.frameHelpDown = rectAt(404);
            In button(summary->data);
            button.skip(340);
            boot_.mapButton.left = button.s32();
            boot_.mapButton.top = button.s32();
            boot_.mapButton.right = button.s32();
            boot_.mapButton.bottom = button.s32();
        } else {
            // (Game 2: the frame's buttons' pressed looks taken from the objects' picture at 398 and 414, their lit
            // looks at 462 and 478; the clock button at 350 and its lit look at 494 (see Engine::frameButtonAt,
            // clickClock).)
            boot_.frameMenuDown = rectAt(398);
            boot_.frameHelpDown = rectAt(414);
            boot_.frameMenuLit = rectAt(462);
            boot_.frameHelpLit = rectAt(478);
            In button(summary->data);
            button.skip(350);
            boot_.clockButton.left = button.s32();  // (both edges in, as game V01's)
            boot_.clockButton.top = button.s32();
            boot_.clockButton.right = button.s32();
            boot_.clockButton.bottom = button.s32();
            boot_.clockButtonLit = rectAt(494);
        }
    } else if (const size_t edgesAt = size_t(layout(Layout::viewEdgesAt)); edgesAt != 0 && summary->data.size() >= edgesAt + 4) {
        // (Games 3 to 5: the edges where the pointer turns the view, across then down, at 355 and 357; 30 and 35 in
        // each game's data.)
        In edges(summary->data);
        edges.skip(edgesAt);
        boot_.horizontalEdge = edges.u16();
        boot_.verticalEdge = edges.u16();
    }
    // (conversationTexts, autotext, font, timings, textbox: not yet parsed from this layout for games 3 to 5.)
}

// The summary (BSUM) that names the text files.
void Engine::readSummaryFileNames(const Chunk* summary) {
    // Layout of game 11. The summary of the version after it has two more names after the
    // autotext's (the typefaces' file and the flags' file) and is otherwise the same.
    In in(summary->data);
    const size_t tallAt = size_t(layout(Layout::tallBarAt));
    if (has(Feature::tallCaptionBar) &&
        summary->data.size() >= tallAt + 16) {
        // (Game 13: the rectangle the task bar's words are written in while it is raised, as
        // the summary gives it, right and bottom one past. Game 12: the same rectangle at the same
        // place, which its raised panel's pointer test and its hover area take. Game 11: the same
        // rectangle, at 276, its summary lacking the two names.)
        In bar(summary->data);
        bar.skip(tallAt);
        boot_.raisedTaskBar.left = bar.s32();
        boot_.raisedTaskBar.top = bar.s32();
        boot_.raisedTaskBar.right = bar.s32();
        boot_.raisedTaskBar.bottom = bar.s32();
    }
    // (Games 6 to 9, which copy the summary whole (474, 480, 476 and 496 bytes): game
    // 11's fields, two bytes further on up to the start time (the conversation texts' name at 157, the autotext's at
    // 190, the first scene, frame and offset at 223, 225 and 227, the hours at 229 and the minutes at 231); no
    // late-night hour or flag; the "more" scene (233) in games 7 to 9 only, taken by the new game in place of the first
    // scene when its own word asks for it; then game 11's from the picture counts to the text box, six rectangles more
    // after the clock highlight, and game 11's from the transparent color to the fast turning time. No font or flags
    // file names.)
    const bool noFontFiles = has(Feature::summaryWithoutFontFiles);
    in.skip(noFontFiles ? 157 : 90 + 0x41);
    boot_.conversationTexts = in.name();
    boot_.autotext = in.name();
    if (summary->data.size() >= kSummaryWithFilesSize && !noFontFiles) {
        boot_.fontFile = in.name();
        boot_.flagsFile = in.name();
    }
    boot_.firstScene.scene = in.u16();
    boot_.firstScene.frame = in.u16();
    boot_.firstScene.verticalOffset = in.u16();
    const uint16_t startHours = in.u16();
    const uint16_t startMinutes = in.u16();
    boot_.startMinutes = uint32_t(startHours) * 60 + startMinutes;
    // (game 10's summary has no late-night hour and flag: its fields after the start time
    // line up with game 11's when these two are left out.)
    const bool studio = summary->data.size() == kStudioSummarySize;
    if (noFontFiles) {
    } else if (summary->data.size() == kDaySummarySize || studio) {
        boot_.valueConditions = true;
        boot_.fontsWithAt = studio;
        boot_.dayValue = in.u8();
        boot_.endOfDayFlag = in.s16();
        boot_.endOfDayHour = in.u16();
        boot_.wakeHour = in.u16();
    } else if (summary->data.size() != kNoLateNightSummarySize) {
        boot_.lateNightHour = in.u16();
        boot_.lateNightFlag = in.s16();
    } else {
        boot_.noLateNightSummary = true;
    }
    if (has(Feature::summaryMoreScene)) {
        boot_.moreScene.scene = in.u16();  // where the menu's "more" pages begin
        boot_.moreScene.frame = in.u16();
        boot_.moreScene.verticalOffset = in.u16();
    }
    // (game 15's summary has, here, two bytes and the studio's web address; and, below, the extra
    // button's place on the screen only, and no inventory box or clock highlight. Game 15
    // copies the summary whole and reads each field in place: the two bytes a closing scene, 9999 (none) in the data,
    // and the address opened by the won game's record (see Engine::openStudioPage).)
    if (studio) {
        in.skip(2);
        boot_.studioAddress = in.name(256);
    }
    in.skip(3);           // picture counts
    in.skip(studio ? 16 : 16 + 16);  // extra button
    boot_.textbox = in.rect();
    if (!studio) in.skip(16 + 16);  // inventory box, clock highlight
    if (noFontFiles) in.skip(6 * 16);
    in.skip(3 + 6);       // transparent color; black and white
    boot_.horizontalEdge = in.u16();
    boot_.verticalEdge = in.u16();
    // The font count; then the makers' figures' font, the version box's and the quotes' fonts, how long the box stays
    // and the figures' place, taken above with the version box (Ctrl+V); and, the name
    // of the log file the original writes only with its INI's DebugOutput setting on, then how long between and how
    // many of a scene film's frames it loads ahead, none of which shows.
    in.skip(2 + 0x1A);
    boot_.minuteLengthMs = uint32_t(std::max<int16_t>(in.s16(), 1));
    // (Games 10 to 15: how long a screen's
    // button shows pressed before it acts (the menu, the help page, the Load & Save screen), as boot_.pressMs is for
    // games 1 and 2.)
    if (has(Feature::buttonPressTime)) boot_.pressMs = in.u16();
    else in.skip(2);
    boot_.dayStartMinutes = in.u16();
    boot_.dayEndMinutes = in.u16();
    const uint8_t ownMoveTimes = in.u8();
    const int16_t slowMove = in.s16();
    // (Games 6 to 9: the two turning times are taken only when the byte before them is set, as games 1 and 2 do; a 0
    // leaves each scene's own. After the fast turning time come four bytes (a byte, a word and a byte, none of them
    // timer lengths), then in games 6 and 7 a buffer's size and in game 8 nothing; game 9 alone ends with game 11's ten
    // lengths of time, which its condition loader names from 5000 up (see readDependencies).)
    if (!noFontFiles || ownMoveTimes != 0) boot_.slowMoveMs = uint32_t(std::max<int16_t>(slowMove, 1));
    // (Game 11: the first turning time is 400 ms, as each scene load sets it, unless the
    // summary's byte asks for the summary's own, as for the second.)
    if (has(Feature::firstTurnTime400) && ownMoveTimes == 0) boot_.slowMoveMs = 400;
    const int16_t fastMove = in.s16();
    if (ownMoveTimes != 0) boot_.fastMoveWord = fastMove;
    boot_.ownMoveTimes = ownMoveTimes != 0;
    if (has(Feature::namedTimeLengths)) {
        in.skip(4);
        for (uint16_t& d : boot_.timerDurations) d = in.u16();
    }
}

// The view (VIEW), the bar (TASK) and the pointers' picture (OB0).
void Engine::readViewBarAndPointerPicture(const std::vector<Chunk>& chunks, const Chunk* view) {
    In viewIn(view->data);
    boot_.viewport = viewIn.rect();

    boot_.captionArea = {boot_.viewport.left, boot_.viewport.bottom + 8, boot_.viewport.right, boot_.viewport.bottom + 34};
    if (const Chunk* task = findChunk(chunks, "TASK")) {
        Rect caption;
        const size_t barButtons = readBar(task->data, boot_.frameImage, caption, boot_.buttons, &boot_.frameDest);
        if (!caption.empty()) boot_.captionArea = caption;
        // A bar of six has, after the phone's place, a button that only shows the player's money, and then help.
        if (barButtons == 6) {
            boot_.purseButton = 4;
            boot_.helpButton = 5;
        }
    }
    // The picture holding the game's own pointer shapes (and other shared interface art).
    if (const Chunk* shared = findChunk(chunks, "OB0")) {
        In i(shared->data);
        // (Games V01, 1 and 2: the boot's picture chunks (FR0, LG0, OB0) give a name in the records' unit, 10 bytes,
        // and the picture's size: 14 bytes in all.)
        i.units = recordUnits_;
        boot_.pointerImage = i.name();
    }
}

// The inventory (INV), in each of its forms.
void Engine::readInventoryChunk(const std::vector<Chunk>& chunks, const Chunk* summary) {
    if (const Chunk* inv = findChunk(chunks, "INV"); inv && boot_.fontsWithAt) {
        // Game 15's, cut down: the items' remarks moved to
        // each character's own PUIV chunk (read with the characters' looks, loadCharacterLooks), the count is given,
        // and an item's lit icon lies at one offset from its plain one for all.
        // (Game 15: the chunk is read once, from the boot file; its first word is how long an
        // item remark's words stay up, in milliseconds (see Engine::handlePointer), and every lit icon is its plain
        // icon moved by the two numbers after the picture's name.)
        In i(inv->data);
        boot_.remarkWordsMs = i.u16();
        boot_.itemIcons = i.name();
        const int32_t litX = i.s32(), litY = i.s32();
        const uint16_t count = i.u16();
        for (uint16_t n = 0; n < count && i.remaining() >= kShortItemSize; ++n) {
            ItemInfo item;
            item.name = i.name(48);
            item.keep = i.u16();
            item.scene = i.u16();
            item.frame = i.u16();  // (the close-up's frame)
            item.icon = i.rect();
            item.litIcon = Rect{item.icon.left + litX, item.icon.top + litY, item.icon.right + litX, item.icon.bottom + litY};
            boot_.items.push_back(std::move(item));
        }
    } else if (const Chunk* inv = findChunk(chunks, "INV"); inv && has(Feature::inventoryChunkWhole)) {
        // (Games 1 to 9: the chunk is copied whole into the inventory's own block, so its
        // layout is that block's. Five forms, told by the engine and, among games 6 to 9, by the item size that
        // fits what follows the head:
        //  - game 1: a head of 500 bytes (the box's places, then the icons' and the item pointers' pictures, 10 bytes
        //    each, at 456); each item 38 bytes: its name (20), what becomes of it after use, its icon; no remarks;
        //  - game 2: a head of 394 (the two pictures, 10 bytes each, at 264, a place, the "cannot" sound's description
        //    of 34 bytes and its words); each item 270: name (48), after use, icon, lit icon, two remarks' words (60
        //    each), then their two sound descriptions;
        //  - games 3 to 6: a head of 457 (the two pictures, 33 bytes each, at 266, a place, the "cannot" sound's
        //    description of 49 bytes and its words); each item 191: name, after use, icon, lit icon, one remark's words
        //    and then its sound description;
        //  - games 7 and 8: the same head; each item 195, with the close-up scene and the continue-sound word of the
        //    scene change that opens it after the after-use word;
        //  - game 9: the same head; each item 365, as in game 7 but with three remarks, each its words and then only
        //    a sound's name of 33.)
        const size_t size = inv->data.size();
        using IL = InventoryLayout;
        IL form = IL(uint8_t(layout(Layout::inventoryChunkForm)));
        if (has(Feature::inventoryFormByItemSize) && size >= 457) {
            if ((size - 457) % 365 == 0) form = IL::threeRemarksWithCloseUp;
            else if ((size - 457) % 195 == 0) form = IL::oneRemarkWithCloseUp;
        }
        boot_.inventoryForm = form;
        // (The layouts with short sound descriptions, of 34 bytes with names of 10; the others' head has the remark
        // words' time at 264; the close-up's two words follow an item's after-use word.)
        const bool shortForm = form == IL::none || form == IL::noRemarks || form == IL::twoRemarks;
        const bool remarkTime = !shortForm;
        const bool closeUp = form == IL::oneRemarkWithCloseUp || form == IL::threeRemarksWithCloseUp;
        const size_t nameSize = shortForm ? 10 : 33, soundSize = shortForm ? 34 : 49;
        // (Game V01: a head of 596 bytes (its own box, below; the icons' and the item
        // pointers' pictures, 10 bytes each, at 552); each item 33 bytes: its name (15), what becomes of it after use,
        // its icon, the first item's word at 611 and icon at 613 as the original reads them.)
        const size_t itemSize = has(Feature::bootSummaryWithPalette) ? 33 : form == IL::noRemarks ? 38 : form == IL::twoRemarks ? 270 : form == IL::oneRemark ? 191
                                : form == IL::oneRemarkWithCloseUp ? 195 : 365;
        // A sound description's name and the volume word it is played at (in the 34-byte form where the records read
        // it, in the 49-byte form after the channel, three words and the loops).
        const auto description = [&](In& in, std::string& name, uint16_t& volume) {
            const size_t at = in.pos();
            name = in.name(nameSize);
            in.seek(at + (shortForm ? 26 : 45));
            volume = in.u16();
            in.seek(at + soundSize);
        };
        In i(inv->data);
        // (Game V01: the box's rectangles (its place, the slider's, the six pieces', the
        // curtains', the empty slot's and the items' icons) go to its copying as they stand, which leaves out the right
        // column and the bottom row; its hits compare against the same numbers, edges in. So they are kept as they
        // stand, where In::rect takes the last column and row in.)
        const auto boxRect = [&](In& in) {
            if (!has(Feature::bootSummaryWithPalette)) return in.rect();
            Rect r;
            r.left = in.s32();
            r.top = in.s32();
            r.right = in.s32();
            r.bottom = in.s32();
            return r;
        };
        // (The inventory box on the frame: the head's slider source rect at 0, its
        // middle at 16, its least and most top at 18 and 20; the curtains' seven frames of a left and a right source
        // at 22 (game 1: 214), the left curtain's place and the right one's right and bottom at 246 (438), the
        // curtains' step time at 262 (454); an empty slot's source after the two pictures' names (game 1: at 484).
        // The box's place is the summary's rect after the text box's.)
        boot_.frameInventory = {};
        // (Game V01: game 1's box (the slider at 0 to 21, the box the summary's rect at 358, its
        // four slots, the paging, the hover and the sounds), but six pieces of the objects' picture at 22 (sources) and
        // 118 (places) drawn over the slots, ten frames of curtains at 214, their places at 534 and step time at 550,
        // the empty slot's source at 580, and a click on the slider taken 5 beside it.)
        if (size >= (form == IL::noRemarks ? 500u : 300u) && summary) {
            BootData::FrameInventory& b = boot_.frameInventory;
            const size_t boxAt = size_t(layout(Layout::inventoryBoxAt));
            if (summary->data.size() >= boxAt + 16) {
                In s(summary->data);
                s.seek(boxAt);
                b.box = boxRect(s);
                b.sliderSource = boxRect(i);
                b.sliderMiddle = i.s16();
                b.sliderLeast = i.s16();
                b.sliderMost = i.s16();
                if (has(Feature::bootSummaryWithPalette)) {
                    b.overlayCount = b.overlays.size();
                    for (auto& [source, place] : b.overlays) source = boxRect(i);
                    for (auto& [source, place] : b.overlays) place = boxRect(i);
                    b.sliderReach = 5;
                }
                b.curtainFrames = has(Feature::bootSummaryWithPalette) ? 10 : 7;
                i.seek(form == IL::noRemarks ? 214 : 22);
                for (size_t k = 0; k < b.curtainFrames; ++k) {
                    b.curtains[k].first = boxRect(i);
                    b.curtains[k].second = boxRect(i);
                }
                b.leftX = i.s32();
                b.leftY = i.s32();
                b.rightRight = i.s32();
                b.rightBottom = i.s32();
                b.stepMs = i.s16();
                i.seek(has(Feature::bootSummaryWithPalette) ? 580 : form == IL::noRemarks ? 484 : form == IL::twoRemarks ? 284 : 332);
                b.emptySource = boxRect(i);
                // (Taking an item plays the BUOK chunk's sound, as an item coming in does; putting one back plays
                // the BULS chunk's in games 1 and 2, the GLOB chunk's in games 3 to 9; the curtains the CURT chunk's.
                // Each on its description's channel, at its volume.)
                const auto sound = [&](const char* tag, BootData::FrameInventory::Sound& out) {
                    const Chunk* c = findChunk(chunks, tag);
                    if (!c || c->data.size() < soundSize) return;
                    In d(c->data);
                    out.name = d.name(nameSize);
                    out.channel = d.u16();
                    d.seek(shortForm ? 26 : 45);
                    out.volume = d.u16();
                };
                sound("BUOK", b.take);
                sound(has(Feature::putBackSoundInBuls) ? "BULS" : "GLOB", b.putBack);
                sound("CURT", b.curtain);
                b.read = !b.box.empty();
            }
            i.seek(0);
        }
        if (remarkTime) {
            i.seek(264);
            boot_.remarkWordsMs = i.u16();
        }
        i.seek(has(Feature::bootSummaryWithPalette) ? 552 : form == IL::noRemarks ? 456 : form == IL::twoRemarks ? 264 : 266);
        boot_.itemIcons = i.name(nameSize);
        boot_.itemPointerImage = i.name(nameSize);
        if (form == IL::noRemarks) {
            i.seek(has(Feature::bootSummaryWithPalette) ? 596 : 500);
        } else {
            i.skip(16);  // an empty slot's source (see above)
            description(i, boot_.cannotSound, boot_.cannotVolume);
            boot_.cannotText = i.pieces(60);
        }
        while (i.remaining() >= itemSize) {
            ItemInfo item;
            item.name = i.name(has(Feature::bootSummaryWithPalette) ? 15 : form == IL::noRemarks ? 20 : 48);
            item.keep = i.u16();
            if (closeUp) {
                // (The original opens a close-up only for a scene other than 0 and 9999.)
                const uint16_t scene = i.u16();
                item.scene = scene == 0 ? kNoScene : scene;
                item.viewKeepsSound = i.u16() != 0;
            }
            item.icon = boxRect(i);
            if (form != IL::noRemarks) item.litIcon = i.rect();
            if (form == IL::twoRemarks) {
                for (size_t k = 0; k < 2; ++k) item.cannotTexts[k] = i.pieces(60);
                for (size_t k = 0; k < 2; ++k) description(i, item.cannotSounds[k], item.cannotVolumes[k]);
            } else if (form == IL::threeRemarksWithCloseUp) {
                for (size_t k = 0; k < 3; ++k) {
                    item.cannotTexts[k] = i.pieces(60);
                    item.cannotSounds[k] = i.name(33);
                }
            } else if (form != IL::noRemarks) {
                item.cannotTexts[0] = i.pieces(60);
                description(i, item.cannotSounds[0], item.cannotVolumes[0]);
            }
            boot_.items.push_back(std::move(item));
        }
    } else if (const Chunk* inv = findChunk(chunks, "INV")) {
        In i(inv->data);
        // (Games 10 to 14: how long an item remark's words stay up, in
        // milliseconds; see Engine::handlePointer.)
        boot_.remarkWordsMs = i.u16();
        boot_.itemIcons = i.name();
        // The later form of this chunk has no name here for the picture of the items as pointers: the
        // pointer table names it. Which form this is shows in what is left over once the items are counted.
        const bool namesPointers = (inv->data.size() - kInventoryHead) % kItemSize == 0;
        if (namesPointers) boot_.itemPointerImage = i.name();
        boot_.cannotSound = i.name();
        // The rest of the sound's description: its channel, three words, its loops, then its two volume words (the
        // first is the one games 10 and 11 play a disabled item's own remark at).
        i.skip(12);
        boot_.cannotVolume = i.u16();
        i.skip(2);
        boot_.cannotText = i.pieces(60);
        while (i.remaining() >= kItemSize) {
            ItemInfo item;
            item.name = i.name(48);
            item.keep = i.u16();
            item.scene = i.u16();
            item.index = i.s16();  // (the table index a kind-4 item names, as the cheat menu shows it)
            item.icon = i.rect();
            item.litIcon = i.rect();  // (the highlighted icon; drawn in games 10 to 14, see renderInterface)
            for (size_t k = 0; k < 3; ++k) {
                item.cannotSounds[k] = i.name();
                item.cannotTexts[k] = i.pieces(60);
            }
            boot_.items.push_back(std::move(item));
        }
    }
}

// The sound of an item coming into the inventory (BUOK).
void Engine::readItemSound(const std::vector<Chunk>& chunks) {
    // The sound played whenever an item comes into the inventory, the boot data's common "BUOK" sound, in
    // games 10 to 15. Taken here in the layout of the games from the third on;
    // the earlier engines' boot data is handled by their own forms.
    if (const Chunk* ok = findChunk(chunks, "BUOK"); ok && has(Feature::itemSoundChunk) && ok->data.size() >= 49) {
        In s(ok->data);
        itemSound_.name = s.name();
        itemSound_.channel = s.u16();
        s.skip(6);  // source, playback kind, play commands
        s.u32();    // loops: once, always
        itemSound_.volume = s.u16();
    }
}

// The frame's buttons from the summary and the clock's switches (CLOK).
void Engine::readFrameButtonsAndClock(const std::vector<Chunk>& chunks, const Chunk* summary) {
    // (Games 3 to 9: game 2's frame buttons in the same order after the inventory
    // box's rectangle (game 3 to 5 at 218, 6 at 284, 7 to 9 at 290): the menu's and the help's pressed looks in the
    // objects' picture 16 and 32 after it, the buttons 48 and 64 after it, their lit looks 80 and 96 after it, and the
    // press time a word 171 after it (see Engine::framePress). Read here, apart from the summary's layouts, since
    // games 3 to 5's and games 6 to 9's summaries are read by different branches above.)
    if (!has(Feature::bootSummaryWithPalette) && has(Feature::frameButtonsAfterInventoryBox)) {
        const size_t boxAt = size_t(layout(Layout::inventoryBoxAt));
        if (summary->data.size() >= boxAt + 173) {
            const auto rectAt = [&](size_t at) {
                In r(summary->data);
                r.skip(at);
                return r.rect();
            };
            boot_.frameMenuDown = rectAt(boxAt + 16);
            boot_.frameHelpDown = rectAt(boxAt + 32);
            boot_.frameMenu = rectAt(boxAt + 48);
            boot_.frameHelp = rectAt(boxAt + 64);
            boot_.frameMenuLit = rectAt(boxAt + 80);
            boot_.frameHelpLit = rectAt(boxAt + 96);
            boot_.framePressMs = uint16_t(summary->data[boxAt + 171] | (summary->data[boxAt + 172] << 8));
            // (Games 3 to 9: the same word times their screens' buttons.)
            boot_.pressMs = boot_.framePressMs;
            // (Games 3 to 9: the frame's clock button 32 before the box's rectangle
            // (both edges in) and its lit look in the objects' picture 112 after it; the clock is game 2's (see
            // clickClock).)
            In c(summary->data);
            c.skip(boxAt - 32);
            boot_.clockButton.left = c.s32();
            boot_.clockButton.top = c.s32();
            boot_.clockButton.right = c.s32();
            boot_.clockButton.bottom = c.s32();
            boot_.clockButtonLit = rectAt(boxAt + 112);
        }
        // (Games 3 to 9: the CLOK chunk in game 2's form, 774 bytes in games 3 and 4; from game 5 on two bytes more,
        // the clock switched off as the game starts (774) and the clock neither sounding nor drawn (775), then parts
        // the games read nowhere (and from game 7 on the switched-off clock's picture, an empty
        // rectangle in every game).)
        // (The chunk itself is kept below, with game 2's.)
        boot_.clockAbsent = false;
        clockOff_ = false;
        if (const Chunk* clock = findChunk(chunks, "CLOK"); clock && clock->data.size() >= 774) {
            if (clock->data.size() >= 776) {
                clockOff_ = clock->data[774] != 0;
                boot_.clockAbsent = clock->data[775] != 0;
            }
        }
    }
    // (Games 10 to 15: the clock starts switched off by CLOK's byte at 774 as
    // games 7 to 9's; nothing else of it shows: no hover names it, and its switched-off picture is an empty rectangle.)
    if (!has(Feature::bootSummaryWithPalette) && has(Feature::clockOffByte)) {
        const Chunk* clock = findChunk(chunks, "CLOK");
        clockOff_ = clock && clock->data.size() >= 776 && clock->data[774] != 0;
    }
}

// The sound of an item put back (GLOB).
void Engine::readPutBackSound(const std::vector<Chunk>& chunks) {
    // (Games 10 and 11: the start also loads the GLOB chunk's sound, in the same
    // layout, onto its channel (20); the open inventory plays it as it takes back the item in hand.)
    putBackSound_ = {};
    if (const Chunk* glob = findChunk(chunks, "GLOB"); glob && has(Feature::putBackSoundGlob) && glob->data.size() >= 49) {
        In s(glob->data);
        putBackSound_.name = s.name();
        putBackSound_.channel = s.u16();
        s.skip(6);
        s.u32();
        putBackSound_.volume = s.u16();
    }
}

// The Cal files opened beforehand (PCAL).
void Engine::readCalList(const std::vector<Chunk>& chunks) {
    // (Games 13 and 14: the boot file must have a PCAL chunk, a count and
    // that many names of 33 bytes, at most 30: the Cal files opened beforehand, the only ones a conversation's sheet
    // may name. A missing chunk or more than 30 names ends the game. Game 2 the same, its
    // names of 10 bytes: the Cal files it opens at the start are these and no others; the package's Cal files are
    // exactly the ones its chunk lists, so the files found are the same.)
    if (has(Feature::calListChunk)) {
        boot_.preloadedCals.clear();
        if (const Chunk* pcal = findChunk(chunks, "PCAL")) {
            In p(pcal->data);
            const size_t nameSize = has(Feature::shortCalNames) ? 10 : 33;
            const uint16_t count = p.remaining() >= 2 ? p.u16() : 0;
            if (count > 30) endProgram("the boot file's PCAL chunk lists more than 30 files");
            for (uint16_t i = 0; i < count && i < 30 && p.remaining() >= nameSize; ++i) boot_.preloadedCals.push_back(lowerAscii(p.name(nameSize)));
        } else {
            endProgram("the boot file has no PCAL chunk");
        }
    }
}

// The music of each place (MMIX) and the parts of the world (ENVS).
void Engine::readMusicPlaces(const std::vector<Chunk>& chunks) {
    if (const Chunk* mix = findChunk(chunks, "MMIX")) {
        In m(mix->data);
        const uint16_t places = m.u16();
        for (uint16_t p = 0; p < places && m.remaining() >= 35; ++p) {
            const std::string place = lowerAscii(m.name());
            std::vector<std::string> pieces(m.u16());
            for (std::string& piece : pieces) piece = m.name();
            boot_.musicPlaces[place] = std::move(pieces);
        }
    }
    // (games 17 and 18, as the original reads its ENVS; game 17's is in game 18's layout) Each part of the world: its
    // code, its name, the scenes run as the main scene comes into it and leaves it, and its pieces of music, kept as
    // the music table's are.
    if (const Chunk* envs = findChunk(chunks, "ENVS"); envs && streamsSideBySide()) {
        In e(envs->data);
        const uint16_t count = e.u16();
        for (uint16_t i = 0; i < count && e.remaining() >= 4 * 33 + 2; ++i) {
            const std::string written = e.name();
            const std::string code = lowerAscii(written);
            BootData::Environment& env = boot_.environments[code];
            env.code = written;
            env.display = e.name();
            env.enterScene = e.name();
            env.exitScene = e.name();
            const int16_t pieces = int16_t(e.u16());
            std::vector<std::string> music;
            for (int16_t p = 0; p < pieces && e.remaining() >= 33; ++p) music.push_back(e.name());
            boot_.musicPlaces[code] = std::move(music);
        }
    }
}

// The journal's and task list's files (PUIH) and the task list's sounds (TSKL).
void Engine::readTaskListLook(const std::vector<Chunk>& chunks) {
    // (game 16) The look's files that build the journal and task list, and the task list's two sounds (as in
    // the original: the first played when a task is ticked off, the second when it cannot be yet).
    // (Game 17 keeps the character's own scenes in those places: read with the list of characters.)
    if (const Chunk* look = findChunk(chunks, "PUIH"); look && look->data.size() >= 133 && !has(Feature::characterBootFiles)) {
        In l(look->data);
        l.skip(1 + 33 + 33);  // the look's own name and its swatch
        boot_.journalPrep = l.name();
        boot_.tasklistPrep = l.name();
    }
    if (const Chunk* tasks = findChunk(chunks, "TSKL")) {
        In t(tasks->data);
        for (BootData::PickedSound* s : {&boot_.taskDoneSound, &boot_.taskNotYetSound}) {
            if (t.remaining() < 2) break;
            const int16_t count = t.s16();
            for (int16_t i = 0; i < count; ++i) s->names.push_back(t.name());
            if (count <= 0) continue;
            s->channel = uint16_t(t.s16());
            t.u32();  // plays
            s->volume = uint16_t(t.s16());
        }
    }
}

// The conversation's replies (UICO) and the text boxes (UICO, SCTB, TBOX).
void Engine::readTextBoxes(const std::vector<Chunk>& chunks, const Chunk* summary) {
    // The conversation pop-up's description ends, in the games that keep replies as records, with the
    // scenes holding each character's replies and then each character's goodbyes.
    if (const Chunk* convo = findChunk(chunks, "UICO")) {
        const size_t tail = kReplyCharacters * 4;
        if (convo->data.size() == kPopupHeaderSize + 16 + tail) {
            In c(convo->data.data() + convo->data.size() - tail, tail);
            for (size_t i = 0; i < kReplyCharacters; ++i) boot_.replyScenes.push_back(c.u16());
            for (size_t i = 0; i < kReplyCharacters; ++i) boot_.goodbyeScenes.push_back(c.u16());
        }
    }
    if (has(Feature::textBoxChunks)) {
        readTextBox(findChunk(chunks, "UICO"), boot_.conversationBox);
        readTextBox(findChunk(chunks, "SCTB"), boot_.captionBox);
        // (The text box description, games 10 to 15: where text begins in the
        // conversation's layout, top then left, and in a caption's, top then left.)
        if (const Chunk* tbox = findChunk(chunks, "TBOX"); tbox && tbox->data.size() >= 80) {
            In t(tbox->data);
            t.seek(32);
            boot_.conversationTop = t.u16();
            boot_.conversationBottomRoom = t.u16();
            boot_.conversationLeft = t.u16();
            boot_.conversationRightRoom = t.u16();
            t.seek(72);
            boot_.captionTop = t.u16();
            t.seek(76);
            boot_.captionLeft = t.u16();
            boot_.captionRightRoom = t.u16();
            t.seek(64);
            boot_.captionPageRight = t.s32();
            t.seek(4);
            boot_.shownTop = t.s32();
            t.seek(12);
            boot_.shownBottom = t.s32();
            t.seek(20);
            boot_.pageTop = t.s32();
            boot_.pageRight = t.s32();
            boot_.pageBottom = t.s32();
            if (tbox->data.size() >= 88) {
                t.seek(84);
                boot_.normalFont = t.u16();
                boot_.litFont = t.u16();
            }
            // (Game 10: the framed text box's surface is the 48th-byte number less the 40th,
            // plus one, across, and the 12th-byte number less the 4th, plus one, down.)
            if (has(Feature::textBoxSizeFromWords) && boot_.noLateNightSummary) {
                t.seek(4);
                const int32_t top = t.s32();
                t.seek(12);
                const int32_t bottom = t.s32();
                t.seek(40);
                const int32_t left = t.s32();
                t.seek(48);
                const int32_t right = t.s32();
                boot_.framedWidth = std::max(right - left + 1, 0);
                boot_.framedHeight = std::max(bottom - top + 1, 0);
            }
        }
    }
    // (Game V01: the text box begins writing in the TBOX chunk's font word at 510, in the color
    // its word at 512 names (0, the first, in its data); a tag in the text changes either.)
    if (has(Feature::bootSummaryWithPalette)) {
        if (const Chunk* tbox = findChunk(chunks, "TBOX"); tbox && tbox->data.size() >= 514) {
            boot_.normalFont = size_t(std::max<int16_t>(int16_t(tbox->data[510] | (tbox->data[511] << 8)), 0));
            boot_.litFont = boot_.normalFont;
        }
    }
    // (Game V01: the text box's TBOX chunk of 518 bytes, game 1's form: the thumb's source in
    // the objects' picture at 0, the window's size at 16 and the page's at 32 (rectangles of four 32-bit numbers); the
    // thumb's middle across at 48 and its top's least and most at 50 and 52; the writing's first row at 54, the room
    // kept at the page's foot at 56, its left at 58 and the room kept at its right at 60; fourteen pieces of the
    // objects' picture (sources from 62, places from 286) drawn over the box; the font (510, above), the color at 512,
    // the spaces a <t> adds at 514 and a page step's share of the window in hundredths at 516. The box's place is the
    // summary's rectangle at 342. Each rectangle is kept as the original hands it to its copying (see FrameTextBox).)
    // (Games 1 and 2: the same box. Game 1's TBOX is this form, its place the summary's
    // rectangle at 356; its writer fills the page with black first and begins in the font at 510. Game 2's is of 528
    // bytes: its writer writes the page twice, first in the font at 514 on the color of the three bytes at 522, then
    // in the lit font at 516 on those at 525; its <t> spaces at 518 and its page step's share at 520; its place the
    // summary's rectangle at 366.)
    boot_.frameTextBox = {};
    const size_t textPlaceAt = size_t(layout(Layout::summaryTextBoxAt));
    if (textPlaceAt != 0 && summary && summary->data.size() >= textPlaceAt + 16) {
        if (const Chunk* tbox = findChunk(chunks, "TBOX"); tbox && tbox->data.size() >= 518) {
            BootData::FrameTextBox& t = boot_.frameTextBox;
            const Bytes& d = tbox->data;
            const auto word = [&](size_t at) { return int32_t(int16_t(d[at] | (d[at + 1] << 8))); };
            const auto exact = [](const Bytes& b, size_t at) {
                In r(b.data() + at, 16);
                Rect out;
                out.left = r.s32();
                out.top = r.s32();
                out.right = r.s32();
                out.bottom = r.s32();
                return out;
            };
            t.place = exact(summary->data, textPlaceAt);
            t.thumbSource = exact(d, 0);
            t.window = exact(d, 16);
            t.page = exact(d, 32);
            t.thumbMiddle = word(48);
            t.trackTop = word(50);
            t.trackBottom = word(52);
            t.penTop = word(54);
            t.bottomRoom = word(56);
            t.left = word(58);
            t.rightRoom = word(60);
            for (size_t k = 0; k < t.ornaments.size(); ++k) {
                t.ornaments[k].first = exact(d, 62 + 16 * k);
                t.ornaments[k].second = exact(d, 286 + 16 * k);
            }
            t.color = word(512);
            t.indent = size_t(std::clamp(word(514), 0, 64));
            t.pageShare = float(double(word(516)) / 100.0);
            if (!has(Feature::bootSummaryWithPalette)) t.font = t.plainFont = word(510);
            if (!has(Feature::bootSummaryWithPalette) && has(Feature::textBoxLitFontWords) && d.size() >= 528) {
                t.font = word(514);
                t.litFont = word(516);
                t.indent = size_t(std::clamp(word(518), 0, 64));
                t.pageShare = float(double(word(520)) / 100.0);
                t.fill = {d[522], d[523], d[524]};
                t.litFill = {d[525], d[526], d[527]};
            }
            t.read = t.page.right > t.page.left && t.page.bottom > t.page.top && t.window.bottom > t.window.top;
        }
    }
}

// The phone (UICL), its pages (UIBW) and the camera (UICM).
void Engine::readPhoneAndCamera(const std::vector<Chunk>& chunks) {
    if (const Chunk* cell = findChunk(chunks, "UICL")) {
        // The later games' phone, with a camera, has its own reading.
        // (Game 10: game 11's form less the two words game 11 writes a text at, every field
        // after them 8 bytes earlier; the first numbers follow by the count it gives, 21 in game 10, 12 in game 11.)
        const bool withoutFontText = has(Feature::phoneWithoutFontText) && boot_.noLateNightSummary && Phone::isKeypadForm(cell->data, true);
        phoneBuilt_ = withoutFontText || Phone::isKeypadForm(cell->data, false);
        if (phoneBuilt_) phone_.load(cell->data, boot_.viewport, withoutFontText);
        else phoneBuilt_ = phone_.loadCameraPhone(cell->data, boot_.viewport);
        if (!phoneBuilt_) log("the phone of this game is of a form not built");
    }
    if (const Chunk* web = findChunk(chunks, "UIBW")) phone_.loadPages(web->data);
    readCamera(findChunk(chunks, "UICM"));
}

// The package's sound channel kinds, pointer shapes, record pointers, device art, money and icon looks.
void Engine::readSoundKindsPointersAndIcons() {
    // Which channels carry voices, music and effects is fixed in the original engines, so the
    // package says it. A screen's own music counts as music, and the set-up page's trial sounds
    // each as the kind they are there to try.
    const char* const kindNames[] = {"voice", "music", "effects"};
    for (int k = 0; k < Mixer::kKinds; ++k) {
        for (const Json& channel : package_->manifest()["sound_channels"][kindNames[k]].array) {
            mixer_.setKind(int(channel.integer(-1)), Mixer::Kind(k));
        }
        mixer_.setKind(kScreenChannel + 1 + k, Mixer::Kind(k));
    }
    mixer_.setKind(kScreenChannel, Mixer::kMusic);
    setBufferLaw();  // (games 3 to 18: their sound layer's volume law)
    // Which pointer shapes are arrows is likewise a matter of the engine version, and the package says it.
    // (A package whose manifest has no such list says nothing: every place then counts as a thing.)
    for (const auto& [shape, way] : package_->manifest()["pointers"]["move"].object) {
        if (!way.str().empty()) pointerMoves_[std::atoi(shape.c_str())] = way.str();
    }
    // And what every kind (or one look of a kind) is for, by the classes the modern view knows (see pointerNow).
    pointerClasses_.clear();
    for (const auto& [shape, named] : package_->manifest()["pointers"]["classes"].object) {
        if (!named.str().empty()) pointerClasses_[shape] = named.str();
    }
    // (Games 1 to 11: the pointer each scene-change type shows over its place, by the package's
    // `record_pointers` word. The word is turned into a shape of the game's table through the arrows the package names
    // above: a direction is the shape named for it, "exit" the shape that turns back, "hotspot" the plain lit pointer.)
    // (Games 4 to 9: the hover gives the directions as named, "exit" kind 3, and every
    // other type, "hotspot" and those the package does not name, kind 1. Games 1 to 3: the
    // same with no directions: "exit" (14, and games 1's and 2's map calls 61 and 62) kind 3, every other type kind 1.
    // Game 3 is told by its boot lacking PLGO.)
    const bool noWays = has(Feature::hoverWithoutDirections) || exitsShowKind3_;
    const bool pointersLit = has(Feature::recordPointersLit);
    recordPointers_.fill(pointersLit ? 1 : -1);
    for (const auto& [key, word] : package_->manifest()["record_pointers"].object) {
        const int type = std::atoi(key.c_str());
        if (type < 0 || type >= 256) continue;
        if (pointersLit && (word.str() == "exit" || word.str() == "hotspot" || noWays)) {
            recordPointers_[size_t(type)] = word.str() == "exit" ? 3 : 1;
            continue;
        }
        const std::string way = word.str() == "exit" ? std::string("back") : word.str();
        if (way == "hotspot") {
            recordPointers_[size_t(type)] = kCursorHotspot;
            continue;
        }
        for (const auto& [shape, named] : pointerMoves_) {
            if (named == way) recordPointers_[size_t(type)] = shape;
        }
    }
    for (const Json& art : package_->manifest()["devices"]["art"].array) {
        if (!art.str().empty()) deviceArt_.push_back(art.str());
    }
    // Which of the things the player has an amount of is money, and in what currency, as the package says (the modern
    // view always shows the money; a package that says nothing shows none).
    {
        const Json& money = package_->manifest()["money"];
        moneyCurrency_ = money["currency"].str();
        moneyIcon_ = money["icon"].str();
        moneyResource_ = money["resource"].type == Json::Type::Number ? int32_t(money["resource"].integer()) : -1;
    }
    // (And, where the game's characters each have their own look on the modern view's controls, the name of each one's
    // variant of the platform's icons, in the order of the game's players: "" for the shared ones.)
    iconVariants_.clear();
    for (const Json& v : package_->manifest()["icon_variants"].array) iconVariants_.push_back(v.str());
    // (And the look of the controls for each character, where the game gives its characters their own: "" the era's.)
    iconThemes_.clear();
    for (const Json& v : package_->manifest()["icon_themes"].array) iconThemes_.push_back(v.str());
}

// The common palette, the frame's picture (FR0), the inventory pop-up (UIIV), the interface's pictures and the clock (CLOK).
void Engine::loadFrameAndObjectPictures(const std::vector<Chunk>& chunks, const Chunk* summary) {
    // (Game V01: the new game and the screens' returns put the first 32 entries of the
    // summary's common palette (its name at 115) into the palette in force. The pointers' picture (OB0) is loaded as
    // the menu screen opens, after the menu picture's own palette has been put in for entries 32 to 255 (the MENU
    // chunk's first name) and the common palette's for 0 to 31; the frame's picture (FR0) at the new game, after the
    // common palette's again. Krolmeister loads both here, with the palette in force so made. The screen's frame is
    // its FR0 picture, drawn whole from the corner under the view.)
    if (has(Feature::bootSummaryWithPalette) && summary->data.size() >= 125) {
        In common(summary->data);
        common.skip(115);
        boot_.commonPalette = common.name(10);
        if (const Chunk* menu = findChunk(chunks, "MENU"); menu && menu->data.size() >= 10) {
            In m(menu->data);
            resources_.applyPalette(m.name(10), 32, 224);
        }
        resources_.applyPalette(boot_.commonPalette, 0, 32);
    }
    // (Game V01; games 1 to 9: the play's frame is FR0's picture, drawn whole, its
    // "FRAME" draw entry the full screen's rectangle of the MENU chunk; its name in the records' unit.)
    if (has(Feature::bootSummaryWithPalette) || has(Feature::framePictureChunk)) {
        if (const Chunk* frame = findChunk(chunks, "FR0"); frame && frame->data.size() >= 10) {
            In f(frame->data);
            f.units = recordUnits_;
            boot_.frameImage = f.name();
        }
    }
    // (Games 8 and 9: the MARK chunk's five rectangles, edges in, are the list entry marks' sources in the objects'
    // picture.)
    boot_.entryMarks.clear();
    if (has(Feature::listEntryMarks)) {
        if (const Chunk* marks = findChunk(chunks, "MARK")) {
            In m(marks->data);
            for (size_t k = 0; k < 5 && m.remaining() >= 16; ++k) boot_.entryMarks.push_back(m.rect());
        }
    }
    // (Games 3 to 9: the frame's text window holds the words: the summary's text box rectangle, the one just before
    // the inventory box's.)
    if (has(Feature::captionsInFrameWindow)) {
        const size_t boxAt = size_t(layout(Layout::inventoryBoxAt));
        if (boxAt >= 16 && summary && summary->data.size() >= boxAt) {
            In s(summary->data);
            s.seek(boxAt - 16);
            const Rect window = s.rect();
            if (!window.empty()) boot_.captionArea = window;
        }
    }
    readInventoryPopup(findChunk(chunks, "UIIV"));
    if (!boot_.itemIcons.empty() && resources_.has(boot_.itemIcons)) itemIcons_ = resources_.image(boot_.itemIcons);
    if (!boot_.pointerImage.empty() && resources_.has(boot_.pointerImage)) pointerPicture_ = resources_.image(boot_.pointerImage);
    if (!boot_.itemPointerImage.empty() && resources_.has(boot_.itemPointerImage)) {
        itemPointerPicture_ = resources_.image(boot_.itemPointerImage);
    }
    if (!boot_.inventoryImage.empty() && resources_.has(boot_.inventoryImage)) {
        inventoryPicture_ = resources_.image(boot_.inventoryImage);
    }
    if (!boot_.frameImage.empty() && resources_.has(boot_.frameImage)) frame_ = resources_.image(boot_.frameImage);
    // (Game V01: the objects' picture (OB0) has the summary's word at 440 as its see-through
    // palette index, which its keyed copies leave out (the clock's and the map's pictures); the clock's CLOK chunk, and
    // the frame's map and clock buttons, the summary's rectangles at 310 and 326 (see openMapWithLooks, tickClock).)
    boot_.clockChunk.clear();
    objectsPicture_ = Surface();
    if (has(Feature::bootSummaryWithPalette) && summary->data.size() >= 442) {
        const Bytes& s = summary->data;
        const auto long32 = [&](size_t at) {
            return int32_t(uint32_t(s[at]) | (uint32_t(s[at + 1]) << 8) | (uint32_t(s[at + 2]) << 16) | (uint32_t(s[at + 3]) << 24));
        };
        boot_.mapButton = Rect{long32(310), long32(314), long32(318), long32(322)};
        boot_.clockButton = Rect{long32(326), long32(330), long32(334), long32(338)};
        boot_.objectsKeyIndex = int16_t(s[440] | (s[441] << 8));
        if (const Chunk* clock = findChunk(chunks, "CLOK"); clock && clock->data.size() >= 694) boot_.clockChunk = clock->data;
        // (Game V01: the items' pointer picture is given the same see-through index as the objects' at
        // its load; the pointer is drawn from either keyed, so both are kept keyed for it.)
        const auto loadKeyed = [&](const std::string& name, Surface& out) {
            if (name.empty() || !resources_.has(name)) return false;
            try {
                const IndexedImage picture = decodeBmp(resources_.data(name), resources_.palette());
                Image drawn = drawIndexed(picture, resources_.palette());
                for (size_t i = 0; i < picture.pixels.size(); ++i) {
                    if (int32_t(picture.pixels[i]) == boot_.objectsKeyIndex) drawn.rgba[i * 4 + 3] = 0;
                }
                out = toSurface(drawn, false);
                return true;
            } catch (const Error& ex) {
                log("the picture " + name + " could not be read: " + ex.what());
                return false;
            }
        };
        if (loadKeyed(boot_.pointerImage, objectsPicture_)) pointerPicture_ = std::make_shared<const Surface>(objectsPicture_);
        Surface items;
        if (loadKeyed(boot_.itemPointerImage, items)) itemPointerPicture_ = std::make_shared<const Surface>(std::move(items));
    }
    // (Game 2: its clock's CLOK chunk, in its own 774-byte form (see tickClock).)
    // (Games 3 to 9: the same form; see the frame's buttons above.)
    if (has(Feature::clockChunk)) {
        if (const Chunk* clock = findChunk(chunks, "CLOK"); clock && clock->data.size() >= 774) boot_.clockChunk = clock->data;
    }
}

// The fonts (FONT and the font file), their rules, and the reply logic.
void Engine::loadFontsAndReplyLogic(const std::vector<Chunk>& chunks, const Chunk* summary) {
    fonts_.load(resources_, boot_.fontFile, boot_.fontsWithAt);
    // (Games 1 and 2: the fonts are the boot's FONT chunk, in V01's 1346-byte form, as
    // many as the summary counts, which the original checks against the chunk's size.)
    // (Games 3 to 9: the same, each font's picture name 33 bytes long; games 6 to 9's
    // fonts have 46 classes and 105 letters. Each game takes as many fonts as the summary says and ends with
    // its box if the chunk is not as many fonts long; the data's chunks are.)
    if (has(Feature::fontChunk)) {
        if (const Chunk* font = findChunk(chunks, "FONT")) {
            const bool wide = has(Feature::wideFontClasses);
            const size_t nameSize = has(Feature::shortFontNames) ? 10 : 33, classes = wide ? 46 : 19, letters = wide ? 105 : 78;
            fonts_.loadFromBootChunk(font->data, font->data.size() / Fonts::bootFontSize(nameSize, classes, letters),
                                [this](const std::string& name) {
                                    return resources_.has(name) ? resources_.image(name) : std::shared_ptr<const Surface>();
                                },
                                nameSize, classes, letters);
        }
    }
    // (Games 6 to 15: the code page's characters their fonts have classes for; games 3
    // to 5 take the letter before a control character again. See Fonts::codePageClasses and
    // redrawOnControl.)
    const FontCodePage page = form<FontCodePage>(Layout::fontCodePage);
    fonts_.codePageClasses(page == FontCodePage::accented ? Fonts::CodePage::Accented
                           : page == FontCodePage::accentedAndEuro ? Fonts::CodePage::AccentedAndEuro
                           : page == FontCodePage::accentedEuroAndSubstitutes ? Fonts::CodePage::AccentedEuroAndSubstitutes
                                                                              : Fonts::CodePage::None);
    fonts_.redrawOnControl(has(Feature::fontRedrawOnControl));
    // (Game V01, in its letter copy: each letter's rectangle is handed to the copy as it stands,
    // so its right column and bottom row are not drawn.)
    fonts_.edgesLeftOut(has(Feature::letterEdgesLeftOut));
    // (Game V01: the boot's FONT chunk, as many fonts as the summary's word at 456 says; each
    // font's picture is the font folder's BMP of its name, copied keyed by the summary's see-through index
    // (word 440), as the objects' picture.)
    if (has(Feature::bootSummaryWithPalette) && summary->data.size() >= 458) {
        if (const Chunk* font = findChunk(chunks, "FONT")) {
            const size_t count = size_t(std::max<int16_t>(int16_t(summary->data[456] | (summary->data[457] << 8)), 0));
            fonts_.loadFromBootChunk(font->data, count, [this](const std::string& name) -> std::shared_ptr<const Surface> {
                if (!resources_.has(name)) return nullptr;
                try {
                    const IndexedImage picture = decodeBmp(resources_.data(name), resources_.palette());
                    Image drawn = drawIndexed(picture, resources_.palette());
                    for (size_t i = 0; i < picture.pixels.size(); ++i) {
                        if (int32_t(picture.pixels[i]) == boot_.objectsKeyIndex) drawn.rgba[i * 4 + 3] = 0;
                    }
                    return std::make_shared<const Surface>(toSurface(drawn, false));
                } catch (const Error& ex) {
                    log("the font picture " + name + " could not be read: " + ex.what());
                    return nullptr;
                }
            });
        }
    }
    // (Games 12 to 15: the new line's step is games 10 and 11's, by the same marks; 12 and 13 read <r> as 11 does,
    // 14 and 15 have no <r>.)
    fonts_.readLineTags(has(Feature::lineTags), has(Feature::returnTag));
    // (Games 1 to 9: the next line's step is a quarter of the letter
    // again, by the font that line begins in.)
    fonts_.quarterLineStep(has(Feature::quarterLineStep));
    // (Game V01: its measuring and its drawing of a line both refuse a mark outside its
    // fonts' 19 classes, with its error box and its end; see Fonts::refuseOthers.)
    if (has(Feature::unknownLetterQuits)) {
        fonts_.refuseOthers([this](unsigned char c) { refusedCharacter(c); });
    } else if (has(Feature::refuseLettersNamed)) {
        // (Games 3 to 5: the same refusal and end, by the measuring and the two line
        // drawings, each with its own message naming the character and the text.)
        fonts_.refuseOthers([this](unsigned char c, const std::string& text, Fonts::Routine routine) {
            messageBoxThenEnd("fonts",
                            routine == Fonts::Routine::Measuring       ? "unsupported_width"
                            : routine == Fonts::Routine::SecondDrawing ? "unsupported_draw_dx"
                                                                       : "unsupported_draw",
                            "a character the fonts have no letter for", int(c), text);
        });
    } else {
        fonts_.refuseOthers(std::function<void(unsigned char)>());
    }
    std::string note;
    programLogic_ = ExeLogic::load(*package_, note);
    // (Game V01 and games 1 to 11: the reply's scene, the item values and the text helper as each game's
    // add-a-reply routines take them; see ExeLogic::applyGameRules. Games 6 to 9 and 11: their installed programs
    // are wrapped, so their packages carry the same decisions as a table, when made with a supplement.)
    if (programLogic_) programLogic_->applyGameRules(layout(Layout::replySceneAt), has(Feature::replyItemValuesHeld), has(Feature::replyLookupCopies));
    if (programLogic_ && programLogic_->fromSupplement()) {
        log("reply logic from a supplement: " + std::to_string(programLogic_->replyCharacters()) + " characters");
    } else if (programLogic_) {
        log("reply logic from the game program: " + std::to_string(programLogic_->replyCharacters()) + " characters");
    } else if (!note.empty()) {
        log("no reply logic from the game program: " + note);
    }
}

// The conversation texts and the autotext added to the text tables.
void Engine::addBootTexts() {
    // (Games 8 to 14: the conversation texts and the autotext go into tables of their own.
    // Games 15 to 18: both into one table, the conversation texts first, a key already there kept, as each game's
    // loader adds them. The other games keep the autotext first.)
    if (textTablesApart()) {
        addTexts(boot_.autotext);
        addTexts(boot_.conversationTexts, true);
    } else if (has(Feature::conversationTextsFirst)) {
        for (const std::string& file : {boot_.conversationTexts, boot_.autotext}) addTexts(file);
    } else {
        for (const std::string& file : {boot_.autotext, boot_.conversationTexts}) addTexts(file);
    }
    // (Game 17: each look's text file is added as the look is taken on; see switchLookScenes.)
}

// ── readers of the boot file's parts ─────────────────────────────────────

size_t Engine::readBar(const Bytes& data, std::string& frame, Rect& caption, std::vector<BarButton>& buttons, Rect* place) const {
    In taskIn(data);
    frame = taskIn.name();
    taskIn.skip(16);  // the part of the picture
    const Rect at = taskIn.rect();
    if (place) *place = at;
    taskIn.skip(16);
    caption = taskIn.rect();
    size_t barButtons = 0;
    buttons.clear();
    while (taskIn.remaining() >= kBarButtonSize) {
        const size_t start = taskIn.pos();
        BarButton button;
        button.image = taskIn.name();
        taskIn.skip(33);  // the picture it lies on
        button.id = taskIn.u32();
        for (Rect& look : button.look) look = taskIn.rect();
        taskIn.skip(16);  // what to restore behind it
        button.area = taskIn.rect();
        taskIn.seek(start + 190);
        button.clickSound = taskIn.name();
        button.remarkChannel = taskIn.u16();
        taskIn.skip(10);
        button.remarkVolume = taskIn.u16();
        taskIn.skip(2);
        button.news = taskIn.rect();
        for (std::string& name : button.remark) name = taskIn.name();
        taskIn.seek(start + kBarButtonSize);
        ++barButtons;
        if (!button.area.empty() && lowerAscii(button.image) != "no_ui_item") buttons.push_back(button);
    }
    return barButtons;
}

bool Engine::readTextBox(const Chunk* chunk, BootData::TextBox& box) const {
    // The pop-up's description: its picture; its parts and places (normal and enlarged, of which the first are
    // used); whether its place is within the scene's; and, at the end of the common part, its slider (the thumb's
    // pictures and its track). Then the text's rectangle: within the pop-up from game 13, on the screen before it.
    if (!chunk || chunk->data.size() < kPopupHeaderSize + 16) return false;
    In in(chunk->data);
    BootData::TextBox b;
    b.image = in.name();
    in.skip(4 + 2);
    b.source = in.rect();
    in.rect();
    b.place = in.rect();
    in.rect();
    const bool inScene = in.u32() != 0;
    in.seek(kPopupHeaderSize - 202);
    b.slider = in.u32() != 0;
    in.seek(kPopupHeaderSize - 198 + 70);
    b.thumbSource = in.rect();
    b.thumbStates[0] = b.thumbSource;
    for (size_t s = 1; s < b.thumbStates.size(); ++s) b.thumbStates[s] = in.rect();
    in.seek(kPopupHeaderSize - 198 + 170);
    b.hoverWord = in.u32() != 0;
    b.pressWord = in.u32() != 0;
    in.seek(kPopupHeaderSize - 198 + 194);
    b.barState = in.s32();
    in.seek(kPopupHeaderSize - 198 + 134);
    b.trackSource = in.rect();  // the track's own picture (drawn for game 13's caption pop-up)
    in.seek(kPopupHeaderSize - 198 + 150);
    b.track = in.rect();
    in.seek(kPopupHeaderSize);
    b.text = in.rect();
    const auto moved = [](Rect r, int32_t x, int32_t y) { return Rect{r.left + x, r.top + y, r.right + x, r.bottom + y}; };
    if (inScene) b.place = moved(b.place, boot_.viewport.left, boot_.viewport.top);
    if (has(Feature::popupTextInPlace)) b.text = moved(b.text, b.place.left, b.place.top);
    if (b.image.empty() || !resources_.has(b.image)) return false;
    box = b;
    return true;
}

// The things the player has an amount of (UIRC): what each starts with, its picture, font and sounds.
void Engine::readResources(const Chunk* res) {
    if (!res) return;
    boot_.resources.clear();
    // The later form gives each a most it may hold, after what it starts with: it is two bytes longer.
    const bool withMost = res->data.size() % kResourceSize != 0 && res->data.size() % (kResourceSize + 2) == 0;
    const size_t size = withMost ? kResourceSize + 2 : kResourceSize;
    for (size_t at = 0; at + size <= res->data.size(); at += size) {
        In r(res->data.data() + at, size);
        BootData::Resource one;
        one.start = r.u16();
        if (withMost) one.most = r.u16();
        one.image = r.name();
        one.source = r.rect();
        one.font = r.u16();
        one.decimals = r.u16();
        one.channel = r.u16();
        one.volume = r.u16();
        for (std::string& sound : one.sounds) sound = r.name();
        boot_.resources.push_back(std::move(one));
    }
}

// The camera (UICM). (Laid out as in games 14, 15 and 16; the chunk's length agrees.)
void Engine::readCamera(const Chunk* cam) {
    if (!cam) return;
    In c(cam->data);
    BootData::Camera k;
    k.image = c.name();
    k.view = c.rect();
    k.most = c.u16();
    k.countValue = c.u8();
    c.skip(2);
    const int16_t sounds = c.s16();
    for (int16_t i = 0; i < sounds; ++i) k.shutter.push_back(c.name());
    if (sounds > 0) {
        k.shutterChannel = uint16_t(c.s16());
        k.shutterLoops = uint32_t(std::max<int32_t>(c.s32(), 1));
        k.shutterVolume = uint16_t(c.s16());
    }
    k.subjects.resize(c.u16());
    for (BootData::Camera::Subject& s : k.subjects) {
        s.scene = c.u16();
        s.area = c.rect();
        s.taken = c.s16();
        s.label = c.s16();
        s.value = c.u8();
        c.skip(1);
    }
    k.built = true;
    boot_.camera = std::move(k);
}

// The inventory pop-up (UIIV): its picture, its part and place, and the slots' places.
void Engine::readInventoryPopup(const Chunk* popup) {
    if (!popup) return;
    In u(popup->data);
    boot_.inventoryImage = u.name();
    u.skip(6);
    boot_.inventorySource = u.rect();
    u.skip(16);
    boot_.inventoryArea = u.rect();
    u.rect();
    const bool inScene = u.u32() != 0;
    u.seek(kPopupHeaderSize + 16 * 16);  // past the header and the slots' places in the picture
    boot_.inventorySlots.clear();
    for (int n = 0; n < 16; ++n) boot_.inventorySlots.push_back(u.rect());
    // (Games 10 to 15: with the description's in-scene word (its 103rd byte)
    // set, the pop-up's place and its slots are the view's, moved by the view's corner: the pop-ups' shared load moves
    // the place, the inventory's own load the sixteen slots.)
    if (has(Feature::inventorySlotsInView) && inScene) {
        const auto moved = [&](Rect r) { return Rect{r.left + boot_.viewport.left, r.top + boot_.viewport.top, r.right + boot_.viewport.left, r.bottom + boot_.viewport.top}; };
        boot_.inventoryArea = moved(boot_.inventoryArea);
        for (Rect& r : boot_.inventorySlots) r = moved(r);
    }
    if (has(Feature::inventoryControls)) readInventoryControls(popup);
    if (has(Feature::inventoryAddLastByte) && popup->data.size() > 1280) boot_.inventoryAddLast = popup->data[1280] != 0;
}

// (Games 10 to 15) the inventory pop-up's own controls (see BootData::
// InventoryControls): the header's close button (its description at byte 311, there when the word at 307 is set) and
// slider (the text pop-ups' form); after the slots, the byte at 1264 (an item coming in while the pop-up is up goes
// last), the byte at 1265 (taking an item closes the pop-up), six entries of 247 bytes from 1266 (a word saying the tab
// is there, the value it chooses, its button's description), six labels' places in the picture from 2748 and the
// chosen label's place at 2844. (The 2876-byte form, games 13 and 14, has a rectangle of 16 bytes after the slots:
// everything from 1264 on lies 16 bytes later.) A button's description: its picture's name and the one it lies on, its number, four
// looks, what it restores, its place (the view's when its in-scene word, 16 bytes on, is set), the hovered-look and
// pointer words, a word, its first state, its press time in ms and its click sound's description.
BootData::PopupButton Engine::readPopupButton(const Bytes& data, size_t at) const {
    In b(data);
    b.seek(at + 66);
    BootData::PopupButton p;
    p.value = b.s32();
    for (Rect& r : p.look) r = b.rect();
    b.rect();
    p.area = b.rect();
    if (b.u32() != 0) p.area = {p.area.left + boot_.viewport.left, p.area.top + boot_.viewport.top,
                                p.area.right + boot_.viewport.left, p.area.bottom + boot_.viewport.top};
    p.hoverLook = b.u32() != 0;
    p.pointerLook = b.u32() != 0;
    b.u32();
    b.u32();
    p.delayMs = b.u32();
    p.sound = b.name();
    if (lowerAscii(p.sound) == "no sound") p.sound.clear();
    p.channel = b.u16();
    b.skip(6);
    b.u32();
    p.volume = b.u16();
    return p;
}

void Engine::readInventoryControls(const Chunk* popup) {
    boot_.inventoryControls = {};
    inventoryTabPressMs_.clear();
    if (!popup || popup->data.size() < 2860) return;
    const size_t later = popup->data.size() >= 2876 ? 16 : 0;
    BootData::InventoryControls& c = boot_.inventoryControls;
    const auto button = [&](size_t at) { return readPopupButton(popup->data, at); };
    In h(popup->data);
    h.seek(307);
    c.closeRead = h.u32() != 0;
    if (c.closeRead) c.close = button(311);
    if (readTextBox(popup, c.slider) && c.slider.slider) {
        // (The slider's own in-scene word, its description's 166th byte: the track is the view's.)
        h.seek(kPopupHeaderSize - 198 + 166);
        if (h.u32() != 0) c.slider.track = {c.slider.track.left + boot_.viewport.left, c.slider.track.top + boot_.viewport.top,
                                            c.slider.track.right + boot_.viewport.left, c.slider.track.bottom + boot_.viewport.top};
    } else {
        c.slider = {};
    }
    h.seek(1264 + later);
    c.addLastWhileOpen = h.u8() != 0;
    c.takeCloses = h.u8() != 0;
    for (size_t i = 0; i < 6; ++i) {
        const size_t at = 1266 + later + i * 247;
        h.seek(at);
        const bool there = h.s32() != 0;
        const int32_t value = h.s32();
        In l(popup->data);
        l.seek(2748 + later + i * 16);
        const Rect label = l.rect();
        if (!there) continue;
        BootData::PopupButton p = button(at + 8);
        p.value = value;
        c.tabs.push_back(p);
        c.labels.push_back(label);
    }
    h.seek(2844 + later);
    c.labelPlace = h.rect();
    c.read = true;
    inventoryTabPressMs_.assign(c.tabs.size(), -1);
}

}  // namespace krol::game
