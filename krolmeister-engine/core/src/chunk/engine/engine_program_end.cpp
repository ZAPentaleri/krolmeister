// Part of the Krolmeister Project (2019-2026).

#include "engine_internal.h"

#include <tuple>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "../records/records.h"

namespace krol::game {

// ── the end of the program, its errors and warnings, and the end of the game 

void Engine::endProgram(const std::string& why, const std::string& error, const std::string& module) {
    log("the original program ends here: " + why);
    // (Games 16 and 17 with the hidden DebugOutput setting on: the error routine's fatal message box, its error and
    // module the original's at that place where the caller gives them (the original's words, from the package), else
    // the reason Krolmeister gives with no module; see programErrorBox.) The box is the
    // platform's, with the stop mark, shown before the game ends; a platform with none shows it as the game closes.
    if (debugOutput_ && endMessage_.empty()) {
        std::string text, caption;
        if (programErrorBox(error.empty() ? why : error, error.empty() ? std::string() : module, true, text, caption) &&
            !showProgramBox(text, caption, BoxShower::Mark::Stop)) {
            endMessage_ = text;
            endCaption_ = caption;
        }
    }
    gameUnderWay_ = false;
    unsaved_ = false;
    quitAsked_ = true;
}

void Engine::programWarning(const std::string& error, const std::string& module) {
    log("the original program warns here: " + error + (module.empty() ? std::string() : " (" + module + ")"));
    // (With DebugOutput on, the original shows the box over the game, with the exclamation mark, and goes on once it
    // is closed: here the box is logged and shown by the platform (setBoxShower), the game's frames paused until OK.)
    std::string text, caption;
    if (debugOutput_ && programErrorBox(error, module, false, text, caption)) {
        log("the warning's box: " + caption + ": " + text);
        showProgramBox(text, caption, BoxShower::Mark::Warning);
    }
}

// (Game V01, with DebugOutput on: an item or event flag condition whose stored value is
// neither 1 nor 2 gives the framework's message box of OK alone (the exclamation mark; its caption the application
// title, the string table's entry the framework takes), its text the original's form for the kind with the record's
// place in the scene and its description; then the game ends. The words are the original's, from the package.)
void Engine::invalidConditionBox(const Record& record, bool inventory) {
    const std::string form = placedText("conditions", inventory ? "inventory_state" : "flag_state");
    const std::string text = form.empty() ? std::string(inventory ? "inventory" : "event flag") + " condition of record " +
                                                std::to_string(record.fromIndex) + " (" + record.description + ") is invalid"
                                          : fillForm(form, {uint32_t(record.fromIndex)}, {record.description});
    log("DebugOutput: " + text);
    const std::string caption = placedText("conditions", "caption");
    if (!showProgramBox(text, caption, BoxShower::Mark::Warning)) {
        endMessage_ = text;  // (a platform without the box shows it as the game closes)
        endCaption_ = caption;
    }
    endProgram("a condition's stored value is neither 1 nor 2");
}

// (Game V01: its errors outside DebugOutput (a character its fonts refuse, a conversation's
// caption without its marks, a text box page overrun) show the framework's message box of OK alone (the exclamation
// mark, the application title as caption: the string table's entry the condition box takes), whatever the settings
// say, then the game ends. The words are the original's, from the package; a package without them gives the
// fallback, Krolmeister's own. Games 1 and 2: their text box's errors the same, the
// caption the same application title, which their packages place with the scene stack's box.)
void Engine::messageBoxThenEnd(const std::string& group, const std::string& name, const std::string& fallback, int letter,
                             const std::string& words) {
    if (quitAsked_) return;
    std::string text = placedText(group, name);
    if (text.empty()) {
        text = fallback + (letter >= 0 ? std::string(" (") + char(letter) + ")" : std::string()) +
               (words.empty() ? std::string() : ": " + words);
    } else {
        // (Games 3 to 5's font refusal names both the character and the text.)
        const size_t at = letter >= 0 ? text.find("%c") : std::string::npos;
        if (at != std::string::npos) text.replace(at, 2, 1, char(letter));
        if (const size_t words_at = text.find("%s", at == std::string::npos ? 0 : at + 1); words_at != std::string::npos) {
            text.replace(words_at, 2, words);
        }
    }
    log("the original's box: " + text);
    std::string caption = placedText("conditions", "caption");
    if (caption.empty()) caption = placedText("scene-stack", "caption");
    if (boxShower_) {
        boxShower_->show(text, caption, BoxShower::Mark::Warning);
    } else {
        endMessage_ = text;  // (a platform without the box shows it as the game closes)
        endCaption_ = caption;
    }
    endProgram(fallback);
}

void Engine::refusedCharacter(unsigned char c) {
    messageBoxThenEnd("fonts", "unsupported", "a character the fonts have no letter for", int(c));
}

// (Games 16 and 17: the error routine writes its text to the log in every case, and shows
// it in a message box only with DebugOutput on (outside the makers' test runs), over the game's window, with the
// warning's or the fatal error's caption and mark. 16's text: the scene's number in its form, then the error after
// its word and the module after its own, each only when given. 17's: the error and the module so, then the scene
// list's word and every stream's entry in the stream list's order (the scene's name, or the word for a stream with
// no scene yet, and the stream's name, in the entry's form), the marks the original trims from the list's end
// trimmed.)
bool Engine::programErrorBox(const std::string& error, const std::string& module, bool fatal, std::string& text,
                             std::string& caption) {
    if (!has(Feature::programWarnings)) return false;
    caption = placedText("program-error", fatal ? "fatal" : "warning");
    if (caption.empty()) return false;
    text.clear();
    if (has(Feature::sceneWarningsByNumber)) text = fillForm(placedText("program-error", "scene"), {current_.scene}, {});
    if (!error.empty()) text += placedText("program-error", "error") + error;
    if (!module.empty()) text += placedText("program-error", "module") + module;
    if (has(Feature::errorBoxListsStreams)) {
        const std::string form = placedText("program-error", "scene_entry"), trimmed = placedText("program-error", "entry_end");
        std::string list;
        for (const auto& s : parallelStreams_) {
            if (s->ended) continue;
            const SceneChange& at = s->main ? current_ : s->current;
            std::string scene = placedText("program-error", "no_scene");
            if (at.scene != kNoScene) {
                const auto named = namedScenes_.find(at.scene);
                scene = named != namedScenes_.end() ? named->second : "S" + std::to_string(at.scene);
            }
            list += fillForm(form, {}, {scene, s->name});
        }
        while (!list.empty() && !trimmed.empty() && trimmed.find(list.back()) != std::string::npos) list.pop_back();
        text += placedText("program-error", "scenes") + list;
    }
    return true;
}

void Engine::gameOver(bool won) {
    // (Games 16 to 18: a game lost goes back at once to the point last
    // kept for a second chance, with no menu between; the original also counts the loss in value -2 (see tick). With
    // no such point kept, the loader cannot open it and the game ends (see endProgram), its error and module the
    // loader's (games 16 and 17: the loader's fatal error for a save it cannot read).)
    if (!won && has(Feature::secondChances) && secondChance_.empty()) {
        endProgram("a game lost, and no second-chance save to load", placedText("program-error", "corrupted"),
                   placedText("program-error", "load_module"));
        return;
    }
    if (!won && has(Feature::secondChances) && !secondChance_.empty()) {
        log("the game is lost");
        lostToSecondChance_ = true;  // (taken at the next tick: the record that lost the game is still running)
        return;
    }
    gameUnderWay_ = false;  // nothing to continue, and nothing to save over the player's last save
    unsaved_ = false;
    log(won ? "the game is won" : "the game is lost");
    openScreen(Screen::Menu);
    if (won) openScreen(Screen::Credits);
}

bool Engine::openStudioPage() {
    if (boot_.studioAddress.empty()) return false;
    const bool opened = linkOpener_ && linkOpener_(boot_.studioAddress);
    log("the game is won: its web address handed to the system" + std::string(opened ? "" : " (not opened)"));
    gameUnderWay_ = false;
    unsaved_ = false;
    quitAsked_ = true;
    return true;
}

void Engine::wonInPlace(bool endsGame) {
    wonInPlace_ = true;
    if (!endsGame) return;
    gameUnderWay_ = false;
    unsaved_ = false;
    log("the game is won");
}

}  // namespace krol::game
