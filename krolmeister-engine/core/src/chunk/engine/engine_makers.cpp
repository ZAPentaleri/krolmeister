// Part of the Krolmeister Project (2019-2026).

#include "engine_internal.h"

#include <cctype>

#include <tuple>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "../records/records.h"

namespace krol::game {

// ── the makers' developer keys and figures overlays ──────────────────────

// The makers' developer keys of games 1 to 16, by the keys' Windows numbers:
//  - Ctrl, Shift and Tab, at any time: developer mode on or off, with a sound: channel 24 played again on turning on
//    and 23 on turning off in games 1 and 2, 23 and 20 in games 3 to 16 (what was last begun there).
//  - In developer mode, Ctrl+X (games 1 to 11) and F10 (1 to 11, 16): the game ends at once, with no question (game
//    1 not while its map is up).
//  - In developer mode, a scene being played and nothing taking typed keys: F1 or P a picture of the screen; D the
//    makers' figures; F the fast conversation mark; E the end conversation mark (games 1 to 10: a conversation's end
//    goes back to the scene pushed, see BranchingConversation); T the timer whose figures show (games 11 to 13: 0 to 9; 14 to 16: 0
//    to 19); C the cheat sheet (game 1 its General sheet, X its Events sheet; games 2 and 3: C, 1, 2 and (3) 3 their
//    sheets). Games 1 to 3 also: F2 the main menu, F3 the load and save screen, F6 the set-up page, F7 the credits;
//    game 1's F4 the continue game (the load of slot 255, the file the save-continue record keeps: Krolmeister's kept
//    second-chance game; nothing when none is kept), game 1's F8 or M the map (opened, or left while it is up); F5, W
//    and Pause are taken and do nothing here. Game 16 also: F7 loads and F8 saves the quick game under the original's
//    name for it; F2, F5 (the original reloads its data archive) and F6 (its window or full screen) do nothing here.
//  - Ctrl+V (games 1 to 15), a scene being played and no conversation running, in developer mode or not: the build
//    line (see buildLineText). M (games 15 and 16), in developer mode or not: the figures' list of the films playing.
// The raycast maze's R and M, and with developer mode on its Page Up, Page Down and Home (games 3 and 6), are its
// record's own (RaycastPuzzle::windowsKey, offered by windowsKey).
// (Game V01's developer keys, and game 1's in its own form:)
//  - Ctrl, Shift and Backspace, at any time: developer mode on or off. The original gives the system's beep (the
//    asterisk's on turning off, the exclamation's on turning on); Krolmeister logs it.
//  - In developer mode, F1 or P: a picture of the screen, taken at the end of the frame in play or on the map (the
//    original writes it as a numbered picture file).
//  - In developer mode, F8 or M, no conversation running: the map, while a scene is played (opened) or while the map
//    is up and shown (left, as its button does).
//  - In developer mode, a scene being played (not the map): D the makers' figures (see renderDeveloperFigures); F the
//    fast conversation mark and E the end conversation mark (see BranchingConversation; both act whether developer
//    mode stays on or not); Ctrl+W a mark nothing in the game reads; and with no conversation running, C the cheat sheet (its eight
//    pages, see openDevSheet), F2 the main menu, F3 the load and save screen, F4 the continue game (the save-continue
//    record's game, Krolmeister's kept second-chance game; nothing when none is kept), F6 the set-up page, F7 the
//    credits; F5 sets a mark nothing reads. The original's F1 asks for the help page only while a picture of the screen
//    is still waiting for its frame's end, which Krolmeister takes at once: so F1 is the picture.
//  - Ctrl+V, no conversation running, in developer mode or not: the version box (see renderVersionBox).
void Engine::developerKeyScreens(int code) {
    if (devSheetOpen_) {
        if (code == 27) closeDevSheet(false);  // (Escape: as the sheet's Cancel)
        return;
    }
    if (code == 8 && shiftHeld_ && controlHeld_) {
        cheatMode_ = !cheatMode_;
        log(std::string("developer mode ") + (cheatMode_ ? "on" : "off"));
        return;
    }
    if (code == 'V' && controlHeld_ && talking_ == nullptr) {
        buildLine_ = true;
        return;
    }
    if (!cheatMode_ || screen_now_ != Screen::Game || loading_) return;
    if (code == 112 || code == 'P') {
        takeScreenPicture();
        return;
    }
    if ((code == 119 || code == 'M') && talking_ == nullptr) {
        if (mapOpen_ && mapShown_ && mapOpening_) {
            startMapClosing(-1);
        } else if (!mapOpen_) {
            askMap();
        }
        return;
    }
    // (Play's step word is Krolmeister's loading_: a scene change asked or a load under way is
    // any step but the running one, so these keys wait for the scene to run. The original also takes D on the map while
    // that word says a change is asked, which never holds there: the map opens only from a running scene, before its
    // records run, and only its own place choice changes the word while it is up. So nothing here acts on the map, as
    // in game 1, whose handler has the same dead branch.)
    if (mapOpen_) return;
    switch (code) {
        case 'D':
            cheatFigures_ = !cheatFigures_;
            return;
        case 'F':
            cheatFast_ = !cheatFast_;
            return;
        case 'E':
            endConvo_ = !endConvo_;
            return;
        case 'W':
            if (controlHeld_) log("developer mode: Ctrl+W (a mark the program never reads)");
            return;
        default:
            break;
    }
    if (talking_ != nullptr) return;
    switch (code) {
        case 'C':
            openDevSheet(0);
            return;
        case 113:
            gameUnderWay_ = true;
            openScreen(Screen::Menu);
            return;
        case 114:
            gameUnderWay_ = true;
            openLoadSave();
            return;
        case 115:
            if (!secondChance_.empty()) {
                const Bytes kept = secondChance_;
                restore(kept);
                gameUnderWay_ = true;
                log("developer mode: the continue game loaded");
            }
            return;
        case 116:
            log("developer mode: F5 (a mark the program never reads)");
            return;
        case 117:
            openScreen(Screen::Setup);
            return;
        case 118:
            openScreen(Screen::Credits);
            return;
        default:
            break;
    }
}

void Engine::developerKey(int code) {
    if (has(Feature::devModeByBackspace)) {
        developerKeyScreens(code);
        return;
    }
    if (code == 9 && shiftHeld_ && controlHeld_) {
        cheatMode_ = !cheatMode_;
        replayChannel(has(Feature::devToggleSoundsOn23And24) ? (cheatMode_ ? 24 : 23) : (cheatMode_ ? 23 : 20));
        log(std::string("developer mode ") + (cheatMode_ ? "on" : "off"));
        return;
    }
    if (devSheetOpen_ && code == 27) {
        closeDevSheet(false);  // (Escape: as the sheet's Cancel)
        return;
    }
    if (startupActive_ || devSheetOpen_ || keyboardWanted_ || plainKeysWanted_ || screen_now_ != Screen::Game || loading_) {
        if (!cheatMode_) return;
    } else if (code == 'V' && controlHeld_ && has(Feature::devVersionBoxKey) && talking_ == nullptr) {
        // (Games 1 to 15: the version box, or after a win a quote, asked for; begun and ended by renderVersionBox, and
        // asking again while it is up changes nothing.)
        buildLine_ = true;
        return;
    } else if (code == 'M' && !controlHeld_ && has(Feature::devFilmsKey)) {
        cheatFilms_ = !cheatFilms_;
        return;
    }
    if (!cheatMode_ || startupActive_ || devSheetOpen_ || keyboardWanted_ || plainKeysWanted_) return;
    // (Game 1: not while its map is up, its main state 5; games 2's and 3's gate on states 5 and 6 never acts, as those
    // games have no such states.)
    const bool mapUp = has(Feature::devMapKeys) && mapOpen_;
    if (((code == 'X' && controlHeld_ && has(Feature::devQuitByControlX)) || (code == 121 && has(Feature::devQuitByF10))) && !mapUp) {
        log("developer mode: the program ends");
        gameUnderWay_ = false;
        unsaved_ = false;
        quitAsked_ = true;
        return;
    }
    if (controlHeld_) return;
    const bool running = screen_now_ == Screen::Game && !loading_;
    if (!running) return;
    if (mapUp && code != 119 && code != 'M') return;  // (the map up: only F8 and M act)
    switch (code) {
        case 112:
        case 'P':
            takeScreenPicture();
            return;
        case 'D':
            cheatFigures_ = !cheatFigures_;
            return;
        case 'F':
            cheatFast_ = !cheatFast_;
            if (has(Feature::devFastShowsFigures) && cheatFast_) cheatFigures_ = true;  // (game 16: turning it on shows the figures)
            return;
        case 'E':
            if (has(Feature::devEndConversationKey)) endConvo_ = !endConvo_;
            return;
        case 'T':
            if (const int timers = layout(Layout::devTimerCount); timers != 0) cheatTimer_ = (cheatTimer_ + 1) % timers;
            return;
        case 'C':
            openDevSheet(0);
            return;
        case 'X':
            if (has(Feature::devEventsSheet)) openDevSheet(1);
            return;
        case '1':
        case '2':
        case '3':
            if (code - '0' <= layout(Layout::devSheetKeys)) openDevSheet(code - '0');
            return;
        default:
            break;
    }
    // (Game 1: F8 or M, with no conversation running, opens the map, or while it runs leaves it as its button does; D
    // does nothing while it is up (its map branch unreachable: the map leaves the scene state at 3).)
    if (has(Feature::devMapKeys) && (code == 119 || code == 'M') && talking_ == nullptr) {
        if (mapOpen_) {
            leaveMap(-1);
        } else {
            askMap();
        }
        return;
    }
    if (has(Feature::devContinueKey) && code == 115) {
        if (secondChance_.empty()) return;
        const Bytes kept = secondChance_;
        restore(kept);
        gameUnderWay_ = true;
        log("developer mode: the continue game loaded");
        return;
    }
    if (has(Feature::devScreenKeys)) {
        if (code == 113) {
            gameUnderWay_ = true;
            openScreen(Screen::Menu);
        } else if (code == 114) {
            gameUnderWay_ = true;
            openLoadSave();
        } else if (code == 117) {
            openScreen(Screen::Setup);
        } else if (code == 118) {
            openScreen(Screen::Credits);
        }
        return;
    }
    if (has(Feature::devQuickSaveKeys) && (code == 118 || code == 119)) {
        const std::string name = placedText("quick-save", "name");
        if (name.empty() || !saves_) return;
        if (code == 119) {
            saves_->write(std::string(kNamedSavePrefix) + name, save());
            log("quick save kept");
            return;
        }
        Bytes kept;
        if (saves_->read(std::string(kNamedSavePrefix) + name, kept)) loadNamed(name);
        else log(placedText("quick-save", "load_failed"));
    }
}

namespace {
// Whether a form of the original's figures has exactly the number places expected, in order ('d' a whole number of any
// width, 'l' a long one, 'f' a fraction, 's' a text), so that it can be filled with them.
bool formHolds(const std::string& form, const char* expected) {
    size_t n = 0;
    for (size_t i = 0; i < form.size(); ++i) {
        if (form[i] != '%') continue;
        size_t j = i + 1;
        if (j < form.size() && form[j] == '%') {  // (a percent sign written as itself)
            i = j;
            continue;
        }
        while (j < form.size() && std::strchr("-0123456789.", form[j])) ++j;
        bool isLong = false;
        while (j < form.size() && (form[j] == 'h' || form[j] == 'l')) isLong = form[j++] == 'l' || isLong;
        if (j >= form.size()) return false;
        const char kind = form[j] == 'd' || form[j] == 'i' ? (isLong ? 'l' : 'd') : form[j] == 'f' ? 'f' : form[j] == 's' ? 's' : '?';
        if (expected[n] != kind) return false;
        ++n;
        i = j;
    }
    return expected[n] == 0;
}
}  // namespace

// The makers' figures of games 1 to 16 (D): written at the top left,
// a line under another, in the original's forms (from the package):
//  - the time the game has run, the scene, its frame and the frames a second; with the software timer counting, its
//    hours, minutes and seconds too (games 1 to 10); game 11: always, with the timer chosen by T and its time; games 12
//    to 15: the timer chosen and its time as one number; game 16: the run time, the rate and the timer;
//  - the scene's time and the pointer on the screen, with the conversation's film while a conversation runs (games 1
//    to 14: spaces in its place otherwise; game 15: the background's name; game 16: neither);
//  - the player's days, hours and minutes (with the minute of the day, games 3 to 15), the pointer in the scene, day or
//    night (and in games 1 to 14 the fast and end conversation marks when set; in 15 and 16 the fast mark after
//    day or night).
// Game 1's light word by the minute of the day as its clock routine sets it: "day" from 07:00 to 18:00, "night" from
// 19:00 to 06:00, dusk between. Game 16's first line: the original's scene word with the scene's number and the frame
// the scene was entered at, and the scene's description, or the original's words for no scene. With M (games 15 and
// 16), a line for each film playing: its name, the original's frame word and its frame, its paused mark while it is
// held, and its mark of a film not of the scene's place. Ctrl+V's box is drawn by renderVersionBox. The game's
// software timer of games 1 to 10 is its one timer, Krolmeister's first. Where they are written: games 1 to 15 in the boot
// font the summary names, from the summary's point (its top left), each line the font's height (its first letter's)
// and 3 lower; game 16 through its interface library's font the summary names, in color 3, each line on its own, left
// and top in a box 200 wide and 50 high from the summary's point, the next line as much lower as
// the one written is high.
// The times are the game's play clock and the scene's, which Krolmeister keeps alike (reset at a new game, counted in
// play, kept with the game). While games 3's and 6's raycast maze runs, its Angle line comes next:
// the original's form with the maze's angle, the angle in degrees, the frames a second, its eye factor, and the
// original's word for walking through walls when that is on (else nothing).
void Engine::renderDeveloperFigures() {
    const MazeFigures maze = mazeFigures_;
    mazeFigures_.shown = false;
    if (!hasDeveloperMode() || screen_now_ != Screen::Game) return;
    if (has(Feature::mapScenesFromChunk) && mapOpen_) return;  // (game 1: the map's scene state leaves the figures undrawn)
    renderVersionBox();
    // (Game V01: drawn while D's mark is set, developer mode on or not; the menu, help, load
    // and save, set-up and credits screens clear the mark as they open, see openScreen.)
    if (!cheatFigures_ || (!cheatMode_ && !has(Feature::figuresWithoutCheatMode))) return;
    // (The frames a second (game 6): counted while the figures show, worked out
    // again once 30 frames are counted as the frames counted over the time since the last, which then stays; with no
    // time gone, it waits for the next frame.)
    ++figuresFrames_;
    if (figuresFrames_ >= 30 && totalTimeMs_ > figuresSince_) {
        figuresRate_ = figuresFrames_ * 1000.0 / double(totalTimeMs_ - figuresSince_);
        figuresFrames_ = 0;
        figuresSince_ = totalTimeMs_;
    }
    const auto form = [this](const char* name) { return placedText("figures", name); };
    std::vector<std::string> lines;
    char buffer[200];
    const auto add = [&](const std::string& f, const char* kinds, auto... values) {
        if (f.empty() || !formHolds(f, kinds)) return;
        std::snprintf(buffer, sizeof buffer, f.c_str(), values...);
        lines.emplace_back(buffer);
    };
    const uint32_t run = totalTimeMs_;
    const int rh = int(run / 3600000), rm = int(run / 60000 % 60), rs = int(run / 1000 % 60);
    const int scene = int(current_.scene), frame = int(current_.frame);
    const FiguresSceneLine sceneLine = this->form<FiguresSceneLine>(Layout::figuresSceneLine);
    if (sceneLine == FiguresSceneLine::sceneDescription) {
        if (current_.scene == kNoScene) lines.push_back(form("no_scene"));
        else lines.push_back(form("scene_word") + Engine::fillForm(form("scene_numbers"), {uint32_t(scene), uint32_t(figuresFrame_)}, {}) + sceneDescription_);
    }
    const size_t chosen = size_t(layout(Layout::devTimerCount) != 0 ? cheatTimer_ : 0) % timers_.size();
    const Timer& t = timers_[chosen];
    const int th = int(t.elapsedMs / 3600000), tm = int(t.elapsedMs / 60000 % 60), ts = int(t.elapsedMs / 1000 % 60);
    const FiguresClockLine clockLine = this->form<FiguresClockLine>(Layout::figuresClock);
    if (isAnyOf(clockLine, {FiguresClockLine::none, FiguresClockLine::timerTime})) {
        if (t.counting()) add(form("clock_timer"), "dddddfddd", rh, rm, rs, scene, frame, figuresRate_, th, tm, ts);
        else add(form("clock"), "dddddf", rh, rm, rs, scene, frame, figuresRate_);
    } else if (clockLine == FiguresClockLine::timerIndex) {
        add(form("clock_index"), "dddddfdddd", rh, rm, rs, scene, frame, figuresRate_, cheatTimer_, th, tm, ts);
    } else if (clockLine == FiguresClockLine::timerIndexMilliseconds) {
        add(form("clock_index"), "dddddfdl", rh, rm, rs, scene, frame, figuresRate_, cheatTimer_, long(t.elapsedMs));
    } else {
        add(form("clock_index"), "dddfdl", rh, rm, rs, figuresRate_, cheatTimer_, long(t.elapsedMs));
    }
    const uint32_t at = sceneTimeMs_;
    const int sh = int(at / 3600000), sm = int(at / 60000 % 60), ss = int(at / 1000 % 60);
    const int px = int(pointerX_), py = int(pointerY_);
    std::string film;
    uint32_t filmFrame = 0;
    Rect filmArea;
    const bool talking = talking_ != nullptr;
    if (talking) clipShowing(film, filmFrame, filmArea);
    if (sceneLine == FiguresSceneLine::sceneDescription) {
        add(form("scene"), "ddddd", sh, sm, ss, px, py);
    } else if (talking) {
        add(form("scene_film"), "ddddds", sh, sm, ss, px, py, film.c_str());
    } else if (sceneLine == FiguresSceneLine::backgroundName) {
        add(form("scene_background"), "ddddds", sh, sm, ss, px, py, sceneArt_.c_str());
    } else {
        add(form("scene_blank"), "ddddd", sh, sm, ss, px, py);
    }
    const uint32_t minutes = playerMinutesInAll();
    const int days = int(minutes / 1440), hours = int(minutes / 60 % 24), mins = int(minutes % 60);
    const Rect& view = boot_.viewport;
    const int vx = px - view.left, vy = py - view.top;
    std::string light = form(isDaytime() ? "day" : "night");
    if (has(Feature::figuresLightByMinutes)) {
        const int m = hours * 60 + mins;
        light = form(m >= 420 && m <= 1080 ? "day" : m >= 1140 || m <= 360 ? "night" : "dusk");
    } else if (has(Feature::figuresLightByTimeWord)) {
        // (Game V01: its time of day word, the clock's.)
        const int tod = timeOfDay();
        light = form(tod == 0 ? "day" : tod == 1 ? "night" : "dusk");
    }
    const FiguresPlayerLine playerLine = this->form<FiguresPlayerLine>(Layout::figuresPlayer);
    if (isAnyOf(playerLine, {FiguresPlayerLine::dayMinutesJoinedMarks, FiguresPlayerLine::joinedMarks})) {
        const std::string mark = light + (cheatFast_ ? form("fast") : std::string());
        if (playerLine == FiguresPlayerLine::dayMinutesJoinedMarks) add(form("player"), "dddddds", days, hours, mins, hours * 60 + mins, vx, vy, mark.c_str());
        else add(form("player"), "ddddds", days, hours, mins, vx, vy, mark.c_str());
    } else {
        const std::string fast = cheatFast_ ? form("fast") : std::string(), end = endConvo_ ? form("end") : std::string();
        if (isAnyOf(playerLine, {FiguresPlayerLine::none, FiguresPlayerLine::plain})) add(form("player"), "dddddsss", days, hours, mins, vx, vy, light.c_str(), fast.c_str(), end.c_str());
        else add(form("player"), "ddddddsss", days, hours, mins, hours * 60 + mins, vx, vy, light.c_str(), fast.c_str(), end.c_str());
    }
    if (maze.shown) {
        const std::string ghost = maze.ghost ? form("ghost") : std::string();
        add(form("angle"), "ddffs", int(maze.angle), int(maze.degrees), figuresRate_, double(maze.height), ghost.c_str());
    }
    if (cheatFilms_ && has(Feature::devFilmsKey)) {
        // (Marked as not of the place when the film's name's first three letters, case ignored, are not: game 15 the background's
        // first three; game 16 the background's name up to its first "_" (none: empty, so every film is marked).)
        const std::string frameWord = form("film_frame"), paused = form("film_paused"), away = form("film_away");
        const size_t cut = sceneArt_.find('_');
        const std::string place = lowerAscii(sceneLine == FiguresSceneLine::backgroundName ? sceneArt_.substr(0, 3) : cut == std::string::npos ? std::string() : sceneArt_.substr(0, cut));
        for (const Resources::OpenFilm& film : resources_.openFilms()) {
            const bool ofPlace = lowerAscii(film.name.substr(0, 3)) == place;
            lines.push_back(film.name + frameWord + std::to_string(film.frame) + (film.held ? paused : std::string()) + (ofPlace ? std::string() : away));
        }
    }
    Surface& out = panels_.loaded() ? panelScreen_ : screen_;
    int32_t y = boot_.figuresY;
    const int32_t x = boot_.figuresX;
    if (has(Feature::figuresTypeset)) {
        for (const std::string& text : lines) {
            if (y >= out.height) break;
            const Surface written = typesetText(text, uint32_t(std::max<int16_t>(boot_.figuresFont, 0)), 4096, -1, false, 3);
            const Rect box{x, y, x + 200, y + 50};
            blit(out, x, y, written, written.bounds(), box.clipped(out.bounds()));
            y += written.height;
        }
        return;
    }
    if (fonts_.count() == 0) return;
    const size_t font = std::min<size_t>(size_t(std::max<int16_t>(boot_.figuresFont, 0)), fonts_.count() - 1);
    const int32_t step = fonts_.letterHeight(font) + 3;
    const Fonts::SecondDrawing secondDrawing(fonts_);  // (games 3 to 5: their figures' drawing;
                                                       // see Fonts::SecondDrawing)
    for (const std::string& text : lines) {
        if (y >= out.height) break;
        fonts_.draw(out, font, x, y, text, out.bounds());
        y += step;
    }
}

// Ctrl+V's box (games 1 to 15): begun on the first frame after
// Ctrl+V, up for the summary's time, then gone. Before the game has once been won, the version box: the summary's three
// title lines and the build line, in the summary's font for it, each line centered across the scene's view, the four
// lines a line and a half apart in a block five lines high centered down the view. After (the won mark, see
// wonMarkAtSceneLoad), a quote instead: the next of the boot's quotes (the count going round), its three lines in the
// summary's font for quotes, placed so in a block four lines high. A line's height is its font's (its first letter's).
void Engine::renderVersionBox() {
    if (!buildLine_) return;
    if (!buildLineBegun_) {
        buildLineBegun_ = true;
        buildLineQuote_ = wonMark_ && !boot_.quotes.empty();
        if (buildLineQuote_) quoteNumber_ = (quoteNumber_ + 1) % int(boot_.quotes.size());
        buildLineUntil_ = totalTimeMs_ + boot_.versionMs;
    } else if (totalTimeMs_ > buildLineUntil_) {
        buildLine_ = buildLineBegun_ = false;
        return;
    }
    if (fonts_.count() == 0) return;
    const size_t font = std::min<size_t>(buildLineQuote_ ? boot_.quoteFont : boot_.versionFont, fonts_.count() - 1);
    std::vector<std::string> lines;
    if (buildLineQuote_) {
        const auto& quote = boot_.quotes[size_t(quoteNumber_) % boot_.quotes.size()];
        lines.assign(quote.begin(), quote.end());
    } else {
        lines = {boot_.versionTitles[0], boot_.versionTitles[1], boot_.versionTitles[2], buildLineText()};
    }
    const Rect& view = boot_.viewport;
    const int32_t h = fonts_.letterHeight(font);
    int32_t y = view.top + (view.height() - (buildLineQuote_ ? 4 : 5) * h) / 2;
    // (Game V01: a quote is the next of QUOT's 32 (the count going round before it is used),
    // its three 60-byte lines in the version box's font, the block four letters high centered down the view, each line
    // a letter and a half below the one before and centered across; the version box the same with its four lines in a
    // block five high. Its line writer puts each letter's bottom row on the place's row, so the row reckoned is the
    // line's foot, not its top.)
    const Fonts::SecondDrawing secondDrawing(fonts_);  // (games 3 to 5: their build line's drawing)
    for (const std::string& text : lines) {
        const int32_t x = view.left + (view.width() - fonts_.width(font, text)) / 2;
        fonts_.draw(screen_, font, x, y, text, screen_.bounds(), has(Feature::figuresLightByTimeWord));
        y += h + h / 2;
    }
}

// Ctrl+V's build line of games 1 to 15, in the original's form (from the package): the program
// file's last-written date and time in the original's own form for it (the package carries the date of the installed
// file; none, and the original's failure gives an empty text), the first three numbers of its version resource's
// FileVersion string, and (games 2 to 15) the word the fourth picks of "Demo", "Beta" and "Final".
std::string Engine::buildLineText() {
    const std::string form = placedText("build-line", "form");
    // (Game V01: its own form with the summary's three words, no date and no kind.)
    if (has(Feature::figuresLightByTimeWord)) {
        if (!formHolds(form, "ddd")) return {};
        char line[64];
        const auto& n = boot_.versionNumbers;
        std::snprintf(line, sizeof line, form.c_str(), int(n[0]), int(n[1]), int(n[2]));
        return line;
    }
    const std::string version = placedText("build-line", "version");
    std::vector<int> numbers;
    for (size_t at = 0; at <= version.size() && numbers.size() < 4;) {
        const size_t end = version.find_first_of(" ,", at);
        const std::string piece = version.substr(at, end == std::string::npos ? std::string::npos : end - at);
        if (!piece.empty()) numbers.push_back(std::atoi(piece.c_str()));
        if (end == std::string::npos) break;
        at = end + 1;
    }
    numbers.resize(4, 0);
    // (Game 1: the three numbers are the summary's words at 90, 92 and 94, as game V01's.)
    if (has(Feature::figuresSummaryWords)) {
        for (size_t k = 0; k < 3; ++k) numbers[k] = boot_.versionNumbers[k];
    }
    std::string date;
    const Json& when = package_->manifest()["program_texts"]["file_date"];
    const std::string dateForm = placedText("build-line", "date_form");
    size_t places = 0;
    bool onlyWhole = true;
    for (size_t i = 0; i < dateForm.size(); ++i) {
        if (dateForm[i] != '%') continue;
        size_t j = i + 1;
        while (j < dateForm.size() && std::strchr("0123456789", dateForm[j])) ++j;
        onlyWhole = onlyWhole && j < dateForm.size() && dateForm[j] == 'u';
        ++places;
        i = j;
    }
    if (when.array.size() == 6 && places == 6 && onlyWhole) {
        char text[64];
        std::snprintf(text, sizeof text, dateForm.c_str(), unsigned(when.array[0].integer()), unsigned(when.array[1].integer()),
                      unsigned(when.array[2].integer()), unsigned(when.array[3].integer()), unsigned(when.array[4].integer()),
                      unsigned(when.array[5].integer()));
        date = text;
    }
    const char* const kinds[3] = {"demo", "beta", "final"};
    const std::string kind = numbers[3] >= 0 && numbers[3] < 3 ? placedText("build-line", kinds[numbers[3]]) : std::string();
    char line[200];
    if (formHolds(form, "sddds")) {
        std::snprintf(line, sizeof line, form.c_str(), date.c_str(), numbers[0], numbers[1], numbers[2], kind.c_str());
    } else if (formHolds(form, "sddd")) {
        std::snprintf(line, sizeof line, form.c_str(), date.c_str(), numbers[0], numbers[1], numbers[2]);
    } else {
        return {};
    }
    return line;
}

// (Game 18's makers' figures, as it writes them over the screen in the summary's font and third text
// color, from the summary's place down, each line under the last: the main scene and its description (the
// heavier); the time the game has run, frames a second, and timer T with its time; the pointer on the screen; the
// game's day and time, the pointer in the scene, day or night (and the F mark); then, with M, each film playing
// (marked when it is not of the part of the world entered) and, with S, each sound. Game 17's figures are the
// same.)
void Engine::renderFigures() {
    if (!hasCheatMenu() || !cheatFigures_ || !cheatMode_) return;
    ++figuresFrames_;
    if (totalTimeMs_ - figuresSince_ >= 1000) {
        figuresRate_ = figuresFrames_ * 1000.0 / double(std::max<uint32_t>(1, totalTimeMs_ - figuresSince_));
        figuresFrames_ = 0;
        figuresSince_ = totalTimeMs_;
    }
    Surface& out = panels_.loaded() ? panelScreen_ : screen_;
    std::vector<std::pair<std::string, bool>> lines;
    const auto named = namedScenes_.find(current_.scene);
    lines.emplace_back((named != namedScenes_.end() ? named->second : "s" + std::to_string(current_.scene)) + ":" + sceneDescription_, true);
    const auto form = [this](const char* name) { return placedText("figures", name); };
    char buffer[200];
    const auto add = [&](const std::string& f, const char* kinds, auto... values) {
        if (f.empty() || !formHolds(f, kinds)) return;
        std::snprintf(buffer, sizeof buffer, f.c_str(), values...);
        lines.emplace_back(buffer, false);
    };
    const uint32_t run = totalTimeMs_;
    // (T: the timer chosen, its time in milliseconds.)
    long timerSeconds = 0;
    if (size_t(cheatTimer_) < timers_.size()) timerSeconds = long(timer(size_t(cheatTimer_)).elapsedMs);
    add(form("run"), "dddfdl", int(run / 3600000), int(run / 60000 % 60), int(run / 1000 % 60), figuresRate_, cheatTimer_, timerSeconds);
    add(form("pointer"), "dd", int(panelX_), int(panelY_));
    const uint32_t minutes = playerMinutesInAll();
    const Rect view = shownViewport();
    const std::string light = form(isDaytime() ? "day" : "night") + (cheatFast_ ? form("fast") : std::string());
    add(form("player"), "ddddds", int(minutes / 1440), int(minutes / 60 % 24), int(minutes % 60), int(panelX_ - view.left),
        int(panelY_ - view.top), light.c_str());
    // (M: each film playing, its name, the original's frame word and its frame, its paused mark while paused, and its
    // mark of a film not of the place when the name's first three letters are not the part of the world the main
    // scene is in. Paused is shown while the original's "pause all" holds them (the cheat menu, its sheet, the modal
    // dialog), and for a film its own record holds (a film told to hold, a random film's hold).)
    if (cheatFilms_) {
        const bool allPaused = cheatOpen_ || sheetOpen_ || windowDisabled_;
        const std::string frameWord = form("film_frame"), paused = form("film_paused"), away = form("film_away");
        for (const Resources::OpenFilm& film : resources_.openFilms()) {
            std::string line = film.name + frameWord + std::to_string(film.frame) + (allPaused || film.held ? paused : std::string());
            const bool ofPart = environment_.size() >= 3 && film.name.size() >= 3 && lowerAscii(film.name.substr(0, 3)) == lowerAscii(environment_.substr(0, 3));
            lines.emplace_back(line + (ofPart ? std::string() : away), false);
        }
    }
    // (S: each channel playing, in the original's form with the channel's name, the sound's (at most 32 letters) and
    // its volume, in the original's order of channels: the ambiences, the effects, the music, the voices. The
    // ambience and effect channels' names are the original's forms with their number among their kind.)
    if (cheatSounds_) {
        static const int order[30] = {6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23,
                                      0, 1, 2, 3, 4, 5, 24, 25, 26, 27, 28, 29};
        static const char* const music[6] = {"channel_theme", "channel_music1", "channel_music2", "channel_music3",
                                              "channel_interface_music", "channel_engine_music"};
        static const char* const voices[6] = {"channel_character_voice", "channel_player_voice", "channel_voice1",
                                              "channel_voice2", "channel_interface_voice", "channel_engine_voice"};
        const std::string lineForm = form("channel");
        for (const int channel : order) {
            const auto found = channelSound_.find(channel);
            if (found == channelSound_.end() || !mixer_.playing(channel)) continue;
            std::string name;
            if (channel >= 6 && channel < 24) {
                const bool ambience = channel < 14;
                name = Engine::fillForm(form(ambience ? "channel_ambience" : "channel_effects"), {uint32_t(channel - (ambience ? 6 : 14))}, {});
            } else {
                name = form(channel < 6 ? music[channel] : voices[channel - 24]);
            }
            add(lineForm, "ssd", name.c_str(), found->second.substr(0, 32).c_str(), int(mixer_.volume(channel)));
        }
    }
    int32_t y = boot_.figuresY;
    for (const auto& [text, heavier] : lines) {
        if (y >= out.height) break;
        const Surface written = typesetText(text, uint32_t(std::max<int16_t>(boot_.figuresFont, 0)), 600, -1, heavier, 3);
        blit(out, boot_.figuresX, y, written, written.bounds(), out.bounds());
        y += written.height;
    }
}


// ── the makers' hidden test mode (games 1 and 2) ────────────────────────
// In the originals: TestingModeEnabled, a line of the game's INI (its data section, 0 as shipped,
// so reached only by editing that file). With it set, after the company logo the game passes the main menu by and
// opens its system-information dialog (one of its dialog resources), which asks the player's name and machine, then a
// screen-flashing test with a button to begin it and one to leave it. Games 1 and 2 only.
// Here, by DD-041, a stub: a hidden setting of Krolmeister's own (off unless a player turns it
// on in the client's settings store), read and logged, and nothing else; neither the dialog nor the test is built.
void Engine::setTestingMode(bool on) {
    if (on && has(Feature::testingModeStub)) log("TestingModeEnabled: set (a stub: nothing is done with it)");
}

}  // namespace krol::game
