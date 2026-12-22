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
#include "engine_panelhost.h"

namespace krol::game {

// ── the engine, its log and its texts ────────────────────────────────────

Engine::Engine(std::shared_ptr<GamePackage> package)
    : package_(std::move(package)), resources_(package_), random_(std::random_device{}()), screen_(kScreenWidth, kScreenHeight) {
    loadBoot();
}

Engine::~Engine() = default;

void Engine::log(const std::string& line) {
#ifdef KROL_TEST_TOOLS
    testhooks::logLine(line);
#endif
    if (log_.size() < 2000) log_.push_back(line);
}

std::vector<std::pair<int16_t, uint8_t>> Engine::takeFlagChanges() {
    std::vector<std::pair<int16_t, uint8_t>> out;
    out.swap(flagChanges_);
    return out;
}

std::vector<std::string> Engine::takeLog() {
    std::vector<std::string> out;
    out.swap(log_);
    return out;
}

std::string Engine::mechanicName(uint8_t type) const { return mechanics_[type]; }

const Engine::PuzzleInfo* Engine::puzzleInfo(const std::string& mechanic) const {
    auto it = puzzles_.find(mechanic);
    return it == puzzles_.end() ? nullptr : &it->second;
}

std::string Engine::text(const std::string& key) const {
    auto it = texts_.find(lowerAscii(key));
    return it == texts_.end() ? "" : it->second;
}

// (Games 8 to 14: a conversation's line and replies and the reply lists ask the conversation
// texts alone, game 14's conversation the autotext after a miss.)
std::string Engine::conversationText(const std::string& key) const {
    if (!textTablesApart()) return text(key);
    auto it = conversationTexts_.find(lowerAscii(key));
    if (it != conversationTexts_.end()) return it->second;
    return has(Feature::conversationTextFallsBack) ? text(key) : std::string();
}

// (Games 12 to 14: the sound record with several names and the timers' alarm sounds (game
// 14 also the joined sounds and the hangman) ask the autotext, then the conversation texts after a miss; games 8 to 11
// the autotext alone.)
std::string Engine::spokenText(const std::string& key) const {
    if (!textTablesApart() || !has(Feature::spokenTextFallsBack) || hasText(key)) return text(key);
    auto it = conversationTexts_.find(lowerAscii(key));
    return it == conversationTexts_.end() ? "" : it->second;
}

bool Engine::hasText(const std::string& key) const { return texts_.count(lowerAscii(key)) != 0; }

// ── texts and their forms ────────────────────────────────────────────────

// A text file's texts (its CVTX chunks) added to the game's text tables, a key already there kept.
void Engine::addTexts(const std::string& file, bool conversation) {
    if (file.empty() || !resources_.has(file)) return;
    std::map<std::string, std::string>& table = conversation ? conversationTexts_ : texts_;
    for (const Chunk& chunk : parseChunks(resources_.data(file))) {
        In t(chunk.data);
        const uint16_t count = t.u16();
        for (uint16_t i = 0; i < count; ++i) {
            const std::string key = lowerAscii(t.name());
            const uint16_t size = t.u16();
#ifdef KROL_TEST_TOOLS
            const bool shadowed = table.count(key) != 0;
            if (testhooks::survey().on) testhooks::survey().textKeys[file + " " + key] = shadowed ? "shadowed" : "kept";
#endif
            table.emplace(key, t.pieces(size));
        }
    }
}

std::string Engine::placedText(const std::string& group, const std::string& name) {
    return placedProgramText(*package_, placedPrograms_, group, name, true,
                             [this](const std::string& file) { log("the packaged program " + file + " could not be read"); });
}

std::string Engine::fillForm(const std::string& form, std::initializer_list<uint32_t> numbers,
                             std::initializer_list<std::string> words) {
    return fillFormList(form, std::vector<int64_t>(numbers.begin(), numbers.end()), std::vector<std::string>(words));
}

std::string Engine::fillFormList(const std::string& form, const std::vector<int64_t>& numbers,
                                 const std::vector<std::string>& words) {
    std::string out;
    auto number = numbers.begin();
    auto word = words.begin();
    for (size_t i = 0; i < form.size(); ++i) {
        if (form[i] != '%' || i + 1 >= form.size()) {
            out += form[i];
            continue;
        }
        size_t j = i + 1;
        if (form[j] == '%') {
            out += '%';
            i = j;
            continue;
        }
        const bool zeros = form[j] == '0';
        size_t width = 0;
        while (j < form.size() && form[j] >= '0' && form[j] <= '9') width = width * 10 + size_t(form[j++] - '0');
        if (j < form.size() && form[j] == 'd') {
            std::string digits = number != numbers.end() ? std::to_string(*number++) : std::string();
            while (digits.size() < width) digits.insert(digits.begin(), zeros ? '0' : ' ');
            out += digits;
            i = j;
        } else if (j < form.size() && form[j] == 's') {
            if (word != words.end()) out += *word++;
            i = j;
        } else {
            out += form[i];
        }
    }
    return out;
}

// ── starting a game ──────────────────────────────────────────────────────

void Engine::start() {
    windowDisabled_ = false;  // (a new game is not held by a dialog)
    wonInPlace_ = false;
    textBoxKept_.reset();  // (game 3: a new game, or a load, takes the maze's map from the text box)
    if (streamsSideBySide()) resetParallelStreams();
    waitingChannel_ = -1;
    barOpenAsked_ = {};
    environment_.clear();
    // (Games 14 and 15: 3000 flags, numbered 1000 to 3999.)
    const size_t ownFlags = has(Feature::threeThousandFlags) ? 3000 : kFlagCount;
    // (Games 1 and 2: a flag is 1 false and 2 true, and their records give
    // those values; a new game's flags start false, 1, as their new-game routines set them.)
    flags_.assign(ownFlags + (lowFlagsApart() ? kLowFlagCount : 0), flagClearValue());
    viewedItem_ = -1;
    viewReturn_ = SceneChange{};
    viewReturn_.scene = kNoScene;
    phoneSceneUp_ = false;
    dropLooseFilms();  // (game 15: the reset drops the films' manager's film, see dropLooseFilms)
    phone_.resetContacts();
    phone_.setOnline({}, {});
    phone_.resetCameraPhone();
    // (Game 15: a new game clears the notebook of the character it begins with alone; the
    // others' are kept from the game before, as they stood, until a brother's first turn takes over the other's.)
    if (has(Feature::notebookPerCharacter)) {
        restoreTasks();
        if (characterNotebooks_.size() < boot_.players.size()) characterNotebooks_.resize(boot_.players.size());
        if (player_ < characterNotebooks_.size()) characterNotebooks_[player_] = {lists_, tickedTasks_, knownEntries_};
        if (!characterNotebooks_.empty()) characterNotebooks_[0] = {};
        lists_.clear();
    }
    tickedTasks_.clear();
    for (IconState& icon : icons_) icon = IconState{};
    iconNews_.fill(0);
    phone_.setNews(0);
    knownEntries_.clear();
    held_.clear();
    remembered_.erase("keypad stage");  // a staged keypad starts afresh with a new game, as in the original
    remembered_.erase("typing score");  // the typing quiz's last score goes with a new game and a load
    if (has(Feature::panelNotebook)) clearLists();
    // (see the saved game's version 20: kept there, not across games)
    if (has(Feature::filmLists)) filmLists_.clear();
    // (Game 12: the torn letter's kept boards go with a new game and with a load.)
    // (Game 14: the torn picture's kept boards and the letter grid's marks go with a new game;
    // a load then takes the saved game's.)
    if (has(Feature::tornPictureMemory)) forgetRemembered("torn picture ");
    if (has(Feature::letterGridMemory)) forgetRemembered("letter grid mark ");
    if (has(Feature::sortingMemory)) forgetRemembered("sorting ");  // (so does the sort's)
    // (So does the car: a new game, or a saved one about to be read, has it where the game puts it.)
    for (auto it = remembered_.begin(); it != remembered_.end();) {
        if (it->first.rfind("car ", 0) == 0) it = remembered_.erase(it); else ++it;
    }
    knownEntriesFresh_ = true;  // a new game has seen no entry: the first ones are new, as in the original
    items_.assign(std::max(kItemCount, boot_.items.size()), false);
    itemOrder_.clear();
    inventoryOpen_ = false;
    resetFrameInventory();  // (games 1 to 9: the box shut, its slider at the top)
    resetFrameText();  // (game V01: the text box's thumb at the top, nothing written)
    // (From game 16 a value never set reads as 0, the table's own default: as in the original, which keeps no
    // "never set" number.)
    // (Game 16 keeps one more after the table: the day value's lead on the midnights passed; see value().)
    writtenValues_.clear();
    matchScores_ = {};  // (game 14: cleared at a new game; a load puts the saved rows back)
    // (Game 16 keeps two places after the table: the day value's lead (see value) and value -2, the count of games
    // lost, as the original keeps it.)
    values_.assign(kValueCount + (has(Feature::lossCount) ? 2 : 0), has(Feature::valuesReadZero) ? 0.0 : kNoValue);
    resourceValues_.clear();
    for (const BootData::Resource& r : boot_.resources) resourceValues_.push_back(double(r.start));
    itemRemarks_.clear();
    remarkSounds_.clear();
    timers_.fill(Timer{});
    replyMarks_.fill(replyMarkOff());  // (games 1 to 10: the reply marks, none set)
    replyMarkMs_.fill(0);
    mapAsked_ = mapOpen_ = false;  // (game 1: its map shut)
    mapFilm_.reset();
    heldItem_ = -1;
    player_ = 0;
    // (Game 15: a new game makes the character named by the list's first byte the one played
    // (the first, 0 in the game's data) and sets that character's "one played" flag, the others' cleared as at a switch
    // (see changePlayerCharacter).)
    if (has(Feature::playedFlagAtNewGame)) setPlayedFlags(player_);
    characters_.assign(boot_.players.size(), CharacterStore{});
    if (player_ < characters_.size()) characters_[player_].played = true;
    if (startPhones_.size() != boot_.players.size()) loadCharacterLooks();
    phones_ = startPhones_;
    for (Phone& p : phones_) {
        p.resetContacts();
        p.setOnline({}, {});
        p.resetCameraPhone();
        p.setNews(0);
    }
    // (Game 15, at the start of the scenes' data: every character but the first takes its default
    // look again; the first keeps the look taken on the look page, which is the one the page sets; see takeLook.)
    for (size_t c = 1; c < chosenLooks_.size() && c < boot_.players.size(); ++c) {
        if (!chosenLooks_[c].empty() && lowerAscii(chosenLooks_[c]) != lowerAscii(boot_.players[c].defaultLook)) {
            takeLook(uint8_t(c), boot_.players[c].defaultLook);
        }
        chosenLooks_[c].clear();
    }
    if (!bars_.empty()) {
        boot_.buttons = bars_[0];
        boot_.frameImage = barFrames_[0];
        if (!textBoxes_.empty()) std::tie(boot_.conversationBox, boot_.captionBox) = textBoxes_[0];
        if (!boot_.frameImage.empty() && resources_.has(boot_.frameImage)) frame_ = resources_.image(boot_.frameImage);
    }
    // (Game 15: the first character's boot chunks back in place, and the money they start with; see
    // applyCharacterLook.)
    if (!characterLooks_.empty()) {
        applyCharacterLook(0);
        resourceValues_.clear();
        for (const BootData::Resource& r : boot_.resources) resourceValues_.push_back(double(r.start));
    }
    // Fix the active phone's UI layout: phone_ still carries the layout of whatever character was
    // playing before this new game began. phones_[0] was just reset from startPhones_[0] (Nancy's
    // boot look), so copying it gives the correct layout with clean runtime state.
    if (player_ < phones_.size()) phone_ = phones_[player_];
    {
        // (Game 2: the riddle's table is in the saved game's state but no new game clears
        // it, so it goes on from the game before.)
        const std::string riddles = has(Feature::riddleTableKept) ? keptTextOf("riddle table") : std::string();
        keptText_.clear();
        if (!riddles.empty()) keptText_["riddle table"] = riddles;
    }
    difficulty_ = 0;
    sceneCounts_.clear();
    playerMinutes_ = boot_.startMinutes;
    minuteProgressMs_ = totalTimeMs_ = sceneTimeMs_ = 0;
    sleepAsked_ = false;
    dayCount_ = 0;
    if (boot_.endOfDayFlag != kNoFlag) values_[boot_.dayValue] = 0;  // (the first day)
    dragging_ = nullptr;
    records_.clear();
    talking_ = nullptr;  // (the records it pointed into are gone; see loadScene)
    choices_.clear();
    colorFade_ = ColorFade{};
    interfacePointer_ = -1;
    interfacePointerLit_ = false;
    sceneNoArt_ = false;
    inNoArtScene_ = false;
    noArtEnteredFrom_ = kNoScene;
    background_.reset();
    backgroundFrameShown_ = -1;
    if (!startKeepsSounds_) mixer_.stopAll();
    randomFilmMarks_ = 0;
    mainRendering_ = true;
    current_ = SceneChange{};
    loading_ = false;
    // (Game V01: the new game takes the summary's palette index, as the current one and the
    // next, and puts the common palette's first 32 entries into the palette in force.)
    if (has(Feature::scenePalettes)) {
        setPaletteIndex(boot_.firstPalette, true);
        if (!boot_.commonPalette.empty()) resources_.applyPalette(boot_.commonPalette, 0, 32);
    }
    // (Games 6 to 9: a new game started for the "more" pages takes the summary's "more"
    // scene in the first scene's place; see openMorePages.)
    changeScene(morePages_ && has(Feature::morePages) ? boot_.moreScene : boot_.firstScene);
    // (Games 17 and 18, at a new game: after the streams are reset, the player switch is made
    // to the first character with no same-look test, so the look last taken on (none at a sitting's first game) is
    // left and the first one taken on, each look's scenes begun on their streams; see switchLookScenes.)
    if (has(Feature::looksSwitchedAtNewGame)) switchLookScenes(lookTaken_, player_);
}

// ── one step ────────────────────────────────────────────────────────────

void Engine::tick(uint32_t deltaMs) {
    mixer_.pass(deltaMs);  // (with no device pulling the mix: see Mixer::setGameClock)
    if (launcherOpen_) {
        tickLauncher(deltaMs);  // (game V01: the title's launcher, before the start-up screens)
        return;
    }
    if (startupActive_) {
        tickStartup(deltaMs);  // (games 1 to 17: the start-up screens, before the menu; engine_menu.cpp)
        return;
    }
    if (panelMenu_) return;  // (the modern view's own menu is up: the game stands still behind it)
    // (Games 1 to 9: the pointer's step runs again once main rendering is on; see pointerStepOffUnrendered.)
    if (devicePointerKept_ && !pointerStepOffUnrendered()) {
        devicePointerKept_ = false;
        pointerX_ = pointerDeviceX_;
        pointerY_ = pointerDeviceY_;
    }
    if (lostToSecondChance_) {
        lostToSecondChance_ = false;
        const Bytes kept = secondChance_;
        if (has(Feature::secondChanceLoadFatal)) {
            // (Games 16, 17 and 18: a second-chance save the loader cannot read ends the
            // game, with the loader's fatal error (its words and module, games 16 and 17, from the package).)
            try {
                restore(kept);
            } catch (const Error& ex) {
                endProgram(std::string("the second-chance save could not be loaded: ") + ex.what(),
                           placedText("program-error", "corrupted"), placedText("program-error", "load_module"));
                return;
            }
        } else {
            restore(kept);
        }
        gameUnderWay_ = true;
        // (Games 16 to 18: once the second chance is loaded, value -2 counts the loss.)
        if (has(Feature::lossCount)) setValue(kLossValue, value(kLossValue) + 1);
        log("second chance: taken");
        return;
    }
    if (!loadNamed_.empty()) {
        const std::string name = std::move(loadNamed_);
        loadNamed_.clear();
        Bytes kept;
        if (saves_->read(std::string(kNamedSavePrefix) + name, kept)) {
            restore(kept);
            gameUnderWay_ = true;
            log("put back: " + name);
            return;
        }
    }
    outlineWork_ = 1;  // an outline takes a moment to work out: one a tick, so that entering a scene does not stall
    openAskedBarIcon();  // (games 10 to 15: a record's opening, made as the step begins)
    if (screen_now_ == Screen::Notebook) {
        tickNotebook(deltaMs);  // the game waits behind the pop-up
        return;
    }
    if (screen_now_ == Screen::Phone) {
        phone_.tick(*this, deltaMs);
        return;
    }
    if (screen_now_ != Screen::Game) {
        tickScreen(deltaMs);  // the game's clock and records wait
        return;
    }
    if (sheetOpen_) {
        tickFlagSheet();
        return;
    }
    if (devSheetOpen_) {
        tickDevSheet(deltaMs);  // (games 1 to 16: the makers' cheat sheet; the game waits under it)
        return;
    }
    if (cheatOpen_ || windowDisabled_) {
        tickCheat();
        return;
    }
    // (Game 1: its map screen, asked for while a scene runs; the scene waits under it. engine_map_clock.cpp.)
    if (mapAsked_ && !loading_ && !mapOpen_) {
        mapAsked_ = false;
        openMap();
    }
    if (mapOpen_) {
        tickMap(deltaMs);
        return;
    }
    // (Game V01 and game 2: their clocks' pictures, in play; engine_map_clock.cpp)
    if (has(Feature::frameClockAsDialog) || frameClockSwitchable()) tickClock(deltaMs);
    if (has(Feature::lightningStorm) && stormOn_ && !loading_) runStorm();  // (game V01: the storm's lightning, each frame of play)
    for (auto it = fades_.begin(); it != fades_.end();) {
        ChannelFade& f = it->second;
        uint32_t left = deltaMs;
        while (left >= f.untilNextMs && f.volume > 0) {
            left -= f.untilNextMs;
            f.untilNextMs = 50;
            f.volume = std::max(0.0, f.volume - f.step);
            mixer_.setVolume(it->first, uint32_t(std::lround(f.volume)));
        }
        f.untilNextMs -= std::min(left, f.untilNextMs);
        it = f.volume <= 0 ? fades_.erase(it) : std::next(it);
    }
    if (effect_.phase == Effect::kFading || effect_.phase == Effect::kHolding) {
        tickEffect(deltaMs);  // as in the original, the game stands still while the picture fades
        // (Games 11 to 15: a press or a letting go made while the picture fades is
        // dropped, not kept for after the fade.)
        if (has(Feature::fadeDropsClicks)) {
            pointerWasDown_ = pointerDown_;
            rightWasDown_ = rightDown_;
        }
        // (Games 2 to 9: a click is a window message the fade's loop does not take, so a
        // let-go made during a cross-fade (kinds 2 and 3) waits and is taken by the new scene on the first frame after
        // the effect, at the pointer's place then. One made during a fade through black (kind 1) is dropped: the
        // game loads the next scene only after that fade, and the load's input reset comes before any frame that
        // tests the click.)
        if (has(Feature::fadeKeepsCrossFadeClick)) {
            if (effect_.kind != 1 && pointerWasDown_ && !pointerDown_) fadeClickKept_ = true;
            pointerWasDown_ = pointerDown_;
            if (effect_.kind == 1) rightWasDown_ = rightDown_;
        }
        return;
    }
    // (Games 13 to 15: a fade through black (kind 3) fades to black and rests there as its
    // scene is left, before the next scene is made ready and its records start; it comes up from black once that
    // scene is ready. Games 7 to 9 the same.)
    if (loading_ && askedEffect_.kind == 3 && has(Feature::blackFadeBeforeLoad) &&
        effect_.phase == Effect::kNone) {
        beginEffect();
        if (effect_.phase == Effect::kFading) return;
    }
    // (Game 16: the fade is worked first each frame. A change of scene asked while it is
    // armed sets it going to its color, the pointer hidden and the mouse off; the change itself waits while the veil
    // goes to its color and rests there, the old scene running on under it, and is made as the veil starts back.)
    bool veiled = false;
    if (has(Feature::fadeVeil)) {
        tickColorFade(deltaMs);
        if (loading_ && colorFade_.state == ColorFade::kArmed) {
            colorFade_.state = ColorFade::kToColor;
            colorFade_.blind = true;
        }
        veiled = loading_ && (colorFade_.state == ColorFade::kToColor || colorFade_.state == ColorFade::kResting);
    }
    // A scene may lead straight to another; follow a bounded number of hops per tick. (Games 17 and 18: the streams'
    // own step makes the change, the scene it stands in run first; see runParallelStreams.)
    refuseKeptChange();  // (game 17: a change asked after the last step, refused as its step would)
    for (int hops = 0; loading_ && !veiled && !streamsSideBySide() && hops < 32; ++hops) {
        loadScene();
        if (!loading_) runRecords();
        refuseKeptChange();
    }

    totalTimeMs_ += deltaMs;
    sceneTimeMs_ += deltaMs;
    // A part of the world's music goes on: when its piece ends, another of the part's pieces is drawn, a silent
    // one among them now and then (the table's "Tacit" pieces), for as long as the scenes are of that part.
    // (Game 15: nothing draws again when a piece ends; a piece is drawn only when a sound naming
    // the part starts, the scene's at a scene load or a sound record's, so once its loops are spent the channel stays
    // quiet until then. Games 13 and 14: the same. Games 17 and 18: the same, the
    // parts' pieces drawn from the world's parts; their scene loads keep no part here.)
    if (!musicPlace_.empty() && has(Feature::musicRedrawnAtPieceEnd) &&
        !mixer_.playing(musicChannel_)) {
        const auto place = boot_.musicPlaces.find(musicPlace_);
        if (place != boot_.musicPlaces.end() && !place->second.empty()) {
            playSound(place->second[krol::UniformInt<size_t>(0, place->second.size() - 1)(musicRandom_)], musicChannel_, musicLoops_, musicVolume_);
        }
    }
    tickTimers(deltaMs);
    minuteProgressMs_ += deltaMs;
    while (minuteProgressMs_ >= boot_.minuteLengthMs) {
        minuteProgressMs_ -= boot_.minuteLengthMs;
        ++playerMinutes_;
    }
    tickDay();
    // (Words said by a sound stay up while the sound plays, however long it is; only then does their time run.)
    const bool stillSaid = captionChannel_ >= 0 && mixer_.playing(captionChannel_);
    // (Game 13: the words a sound record put up come down the moment its sound stops.)
    if (has(Feature::captionEndsWithSound) && captionChannel_ >= 0 && !stillSaid && !captionLasting_) {
        caption_.clear();
        captionChannel_ = -1;
        captionMs_ = 0;
    }
    if (captionMs_ > 0 && !captionLasting_ && !stillSaid) {
        captionMs_ = captionMs_ > deltaMs ? captionMs_ - deltaMs : 0;
        if (captionMs_ == 0) caption_.clear();
    }

    drawables_.clear();
    textBoxPicture_.reset();
    tickFrameInventory();  // (games 1 to 9: the inventory box's curtains step)
    handlePointer(deltaMs);
    keyboardRequested_ = false;
    plainKeysRequested_ = false;
    keyCodesRequested_.reset();
    arrowsRequested_ = false;
    spaceRequested_ = false;
    if (heldUntilMs_ != 0 && totalTimeMs_ >= heldUntilMs_) held_.clear();
    for (const Drawable& d : held_) draw(d);
    if (streamsSideBySide()) runParallelStreams(deltaMs);
    else if (!loading_ || veiled) runRecords();
    if (!looseFilms_.empty()) stepLooseFilms();  // (game 15: the films' manager's frame step; see LooseFilm)
    if (has(Feature::anchoredSoundPans)) stepAnchoredPans();  // (game V01: the pans of sounds anchored to a frame, see anchorSoundPan)
    stepSound3D();  // (games 3 to 15: the listener's turn with the view and the sounds placed in space)
    if (boot_.frameTextBox.read) tickFrameText();  // (game V01: the text box's step mark, see "The text box on the frame")
    if (panels_.loaded()) takePanelKeys();
    // (Games 1 to 9: while an arrow key's word is set in play the pointer's step, which
    // also picks its shape and what it is over, does not run: the shape stays as it was; see takeArrowKey.)
    // (Games 3 to 15: likewise while a film or (7 to 15) a scene effect has left the pointer's step out; see
    // filmPointerOff.)
    if (!(arrowKeyWordSet() && has(Feature::arrowKeyFreezesPointer) && screen_now_ == Screen::Game) && !filmPointerOffNow()) choosePointer();
    // (lit through Engine_CursorHot)
    if (has(Feature::pointerHotByPanels) && interfacePointerLit_) pointerOver_ = true;
    keyboardWanted_ = keyboardRequested_;
    if (keyboardWanted_) typingChars_ = typingRequestedChars_;
    plainKeysWanted_ = plainKeysRequested_;
    keyCodesWanted_ = keyCodesRequested_;
    if (!keyboardWanted_ && !plainKeysWanted_ && keyCodesWanted_.none()) keys_.clear();
    arrowsWanted_ = arrowsRequested_;
    if (!arrowsWanted_) arrows_.clear();
    spaceWanted_ = spaceRequested_;
    if (panels_.loaded()) syncPanels();
    render();
}

// ── drawing a frame ──────────────────────────────────────────────────────

void Engine::render() {
    ++framesDrawn_;  // (counted when not drawn too, so that nothing waits on a picture never made)
    if (!drawing_ || !picturing_) {
        if (!drawing_ && fadesWithoutPictures_) applyEffect();  // (see setFadesWithoutPictures)
        return;
    }
    if (launcherOpen_) {
        renderLauncher();
        return;
    }
    if (startupActive_) {
        renderStartup();
        return;
    }
    // (Game V01: a palette change of way 1 first fills the whole screen with the boot
    // summary's color entry and shows it, then changes the palette; the frame after draws the scene again. See
    // Engine::blankScreen.)
    if (blankScreen_) {
        blankScreen_ = false;
        fill(screen_, screen_.bounds(), blankRgb_);
        return;
    }
    // (The screen is blanked first: game 14's frame picture is see-through where the words are written,
    // and the words of a frame before would otherwise stay.)
    fill(screen_, screen_.bounds(), rgb(0, 0, 0));
    // (A frame picture as high as the screen is drawn whole at the corner, the bar part of it where the boot data
    // places the bar. One that is the bar alone, as game 14's and game 15's (95 high), goes where the boot data
    // places the bar, at the screen's foot.)
    if (frame_) {
        const bool barOnly = frame_->height < screen_.height && !boot_.frameDest.empty();
        blit(screen_, barOnly ? boot_.frameDest.left : 0, barOnly ? boot_.frameDest.top : 0, *frame_, frame_->bounds(), screen_.bounds());
    }
    const Rect& view = boot_.viewport;
    if (background_ && backgroundFrameShown_ != current_.frame) {
        try {
            backgroundFrame_ = toSurface(background_->frame(current_.frame), false);
            // (Game V01: a film its summary marks half-size is drawn doubled, each pixel
            // twice across and each row twice down, so the scene's space is the doubled picture. Its other way of
            // doubling, with its InterlacedVideo setting on (off as installed; the set-up screen's second box), leaves
            // every second row black.)
            if (filmWindow() && filmWindow_.doubled) {  // (game 1 the same; none of its scenes is so marked)
                backgroundFrame_ = doubledSurface(backgroundFrame_, has(Feature::interlacedVideo) && settings_.interlacedVideo);
            }
        } catch (const Error& ex) {
            log(std::string("scene art frame could not be decoded: ") + ex.what());
        }
        backgroundFrameShown_ = current_.frame;
    }
    // "Main rendering off", as the original has it (game 12 among them): the record clears a mark that
    // says the view is to be drawn anew, and nearly every record that draws something sets the mark again. So
    // the view keeps the picture it had until something is drawn, and is never blanked. Here: while it is off
    // and no record has anything to draw, the view as it was last drawn is shown; as soon as one has, it is on
    // again. (Games 10 to 12: the mark is set only by the records
    // that write it, as they start or by a word of their own (startsMainRendering, the conversations, the films' and
    // changes' words); a record drawing on from before does not set it again, so the picture stays as it was.)
    //
    // A frame in which a record has just asked for another scene is not a whole picture: the records after it
    // were not run (they belong to the scene being left), so whatever they draw is missing: a character's
    // clip, the front of a desk over it, the clip over a conversation's still background. Such a frame is
    // not shown; the view keeps its last whole picture for it. (Games 11 to 15: no picture is
    // made in that frame; without it a character was gone, or stood in another pose, for one frame at every such
    // change. Game 16: every record of its list runs, the change only makes the next scene
    // beside the one shown, which goes on running and being drawn until the next is ready and takes its place; each
    // pass draws and presents with no test of a change, so the frame is shown.)
    // (Game 16: while its fade holds back a change of scene, the old scene is drawn on under the veil.)
    const bool veiled = has(Feature::fadeVeil) && (colorFade_.state == ColorFade::kToColor || colorFade_.state == ColorFade::kResting);
    const bool unfinished = loading_ && !veiled && !has(Feature::sceneReadiedBeside) && viewKept_.width == view.width() &&
                            viewKept_.height == view.height();
    const bool drawnOn = std::any_of(drawables_.begin(), drawables_.end(), [](const Drawable& d) { return d.turnsRenderingOn; });
    if (!mainRendering_ && drawnOn && !unfinished && !rendersByRecordWords()) mainRendering_ = true;
    const bool kept = unfinished || (!mainRendering_ && viewKept_.width == view.width() && viewKept_.height == view.height());
    // (Games 1 to 9, in their frame steps: with the word 0 the step stops after the
    // records have run: the render list (the scene, the records' pictures, the frame, the text box and the pointer,
    // which is the list's top entry) is neither drawn nor shown, and the pointer's step is not run, so the screen keeps
    // the whole picture last shown, the pointer frozen in it. Krolmeister keeps that picture, pointer and all;
    // the makers' figures and sheet are drawn over it. Not while a fade of the scene's leaving is asked or
    // under way (see applyEffect).)
    if (rendersByRecordWordsKeepScreen() && kept && effect_.phase == Effect::kNone && askedEffect_.kind == 0 &&
        screenKept_.width == screen_.width && screenKept_.height == screen_.height) {
        blit(screen_, 0, 0, screenKept_, screenKept_.bounds(), screen_.bounds());
        renderDeveloperFigures();
        renderDevSheet();
        return;
    }
    // (Games 10 to 12: a frame is shown only after the
    // records have run, with main rendering on and the scene running; otherwise nothing reaches the screen, which
    // keeps the whole picture last shown, the bar and the pop-ups with it. Only the pointer moves.)
    const bool keepsScreen = has(Feature::screenKeptUntilRendered);
    if (keepsScreen && kept && screenKept_.width == screen_.width && screenKept_.height == screen_.height) {
        blit(screen_, 0, 0, screenKept_, screenKept_.bounds(), screen_.bounds());
        renderDeveloperFigures();
        renderDevSheet();
        if (pointerShown_) withoutPointer_ = screen();
        renderPointer();
        return;
    }
    // (Where the scene's space starts on the screen: the view's corner, above it by the window's top (game V01).)
    const int32_t sceneTop = view.top - sceneScroll();
    if (kept) {
        blit(screen_, view.left, view.top, viewKept_, viewKept_.bounds(), view);
    } else if (!backgroundFrame_.pixels.empty()) {
        blit(screen_, view.left, sceneTop, backgroundFrame_, backgroundFrame_.bounds(), view);
    } else {
        fill(screen_, view, rgb(0, 0, 0));
    }
    // (By layer; within a layer in the order the records drew; within
    // one record's drawing by its parts' own order.)
    std::stable_sort(drawables_.begin(), drawables_.end(), [](const Drawable& a, const Drawable& b) {
        if (a.z != b.z) return a.z < b.z;
        if (a.group != b.group) return a.group < b.group;
        return a.sub < b.sub;
    });
    for (const Drawable& d : drawables_) {
        if (kept) continue;
        if (d.background) {
            if (!backgroundFrame_.pixels.empty()) blit(screen_, view.left + d.x, sceneTop + d.y, backgroundFrame_, d.source, view);
            continue;
        }
        if (!d.surface) continue;
        if (d.added >= 0) blitAdded(screen_, view.left + d.x, sceneTop + d.y, *d.surface, d.source, view, uint32_t(d.added));
        else blit(screen_, view.left + d.x, sceneTop + d.y, *d.surface, d.source, view);
    }
    // (The view as now drawn is kept, for a time when main rendering is off or a frame is unfinished.)
    if (mainRendering_ && !kept) {
        if (viewKept_.width != view.width() || viewKept_.height != view.height()) viewKept_.resize(view.width(), view.height());
        blit(viewKept_, 0, 0, screen_, view, viewKept_.bounds());
    }
    if (cameraOpen_ && resources_.has(boot_.camera.image)) {
        if (!cameraPicture_) cameraPicture_ = resources_.image(boot_.camera.image);
        const Rect box = cameraBox();
        blit(screen_, view.left + box.left, view.top + box.top, *cameraPicture_, boot_.camera.view, view);
    }
    if (!modern()) {  // in the modern presentation the platform shows these itself
        if (!panels_.loaded()) {
            // (Games 3 and 6: the raycast maze's map in the text box, the box cleared black under it. Game 3: the map
            // left there as the maze ended stays until words are next written in the box, see keepInTextBox; game 6 the
            // same.)
            if (textBoxKept_ && (!caption_.empty() || !choices_.empty())) textBoxKept_.reset();
            const std::shared_ptr<const Surface>& boxPicture = textBoxPicture_ ? textBoxPicture_ : textBoxKept_;
            if (boxPicture && !boot_.textbox.empty()) {
                fill(screen_, boot_.textbox, rgb(0, 0, 0));
                blit(screen_, boot_.textbox.left, boot_.textbox.top, *boxPicture, boxPicture->bounds(), boot_.textbox);
            }
            renderText();
            renderInterface();
            if (textBoxUp_) renderTextBox();
        }
    }
    if (has(Feature::fadeVeil)) drawColorFade();
    // (Games 2 to 9: the pointer is the draw list's top entry, so the effect takes its
    // pictures from the frame as drawn with the pointer in it; while the effect moves or rests nothing is drawn anew,
    // so the pointer stays frozen in its pictures, and outside them where the last frame left it. Games 7 to 9 leave
    // the pointer out of that frame and every one until the effect ends; see beginEffect.)
    const bool pointerInEffect = has(Feature::pointerFrozenInEffect);
    if (!pointerInEffect) applyEffect();
    if (panels_.loaded()) composePanels();
    // (The picture kept for games 10 to 12 is the game's own, without the makers' figures and sheet over it.)
    if (keepsScreen && mainRendering_ && !kept) screenKept_ = screen_;
    renderMap();
    renderClock();  // (game V01: its clock, over the frame and the map)
    renderFigures();
    renderDeveloperFigures();
    renderFlagSheet();
    renderDevSheet();
    // (Games 2 to 9: an effect begun as its scene was left starts from the screen as last shown, pointer and all.)
    if (pointerInEffect && effect_.phase == Effect::kFading) {
        if (shown_.width == screen_.width && shown_.height == screen_.height) screen_ = shown_;
        drawEffect(1.0);
        return;
    }
    // The picture as it is without the pointer is kept, for a pop-up to be drawn over.
    if (pointerShown_) withoutPointer_ = screen();
    renderPointer();
    if (pointerInEffect) applyEffect();
    // (Games 1 to 9: the whole picture as shown, pointer and all, kept for a time main rendering is off; see
    // above.)
    if (rendersByRecordWordsKeepScreen() && mainRendering_ && !kept && effect_.phase == Effect::kNone) screenKept_ = screen_;
}

}  // namespace krol::game
