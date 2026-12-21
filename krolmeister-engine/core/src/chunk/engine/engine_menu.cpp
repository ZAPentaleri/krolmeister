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

// ── the menu and help screens ───────────────────────────────────────────

// The menu: its picture, then where each button is and its three other looks.
// The help page: its picture, the Done button and its two other looks.
// (Games 1 and 2, as their boot data has them: these chunks name their pictures and sounds in the records' unit,
// 10 bytes, so each is read in the units the package gives.)
void Engine::loadScreens(const std::vector<Chunk>& chunks) {
    boot_.menu.pressedOnly = false;
    if (const Chunk* menu = findChunk(chunks, "MENU"); menu && recordUnits_.name == 10 && menu->data.size() == 160) {
        // (Games V01 and 1, told by the chunk's form: the picture's name (10 bytes), its
        // size, a word, the part shown, then the eight buttons' places and their pressed looks, each four 16-bit words,
        // inclusive; no lit or switched-off looks. Game 2's 544-byte chunk is the later form below:
        // places, pressed, switched-off and lit looks, 32-bit.)
        boot_.menu.pressedOnly = true;
        In in(menu->data);
        in.units = recordUnits_;
        boot_.menu.image = in.name();
        in.skip(6);
        boot_.menu.source = in.rect();
        for (size_t i = 0; i < 8; ++i) boot_.menu.place[i] = in.rect16();
        for (size_t i = 0; i < 8; ++i) boot_.menu.down[i] = in.rect16();
    } else if (const Chunk* menu = findChunk(chunks, "MENU")) {
        In in(menu->data);
        in.units = recordUnits_;
        boot_.menu.image = in.name();
        in.skip(6);  // the picture's size, and a 16-bit number (games 2 to 9 use none of the three)
        boot_.menu.source = in.rect();
        // The four parallel arrays (place/down/disabled/lit) divide what remains equally.
        // Earlier games have 8 items; later ones 9.
        const size_t count = std::min(in.remaining() / (4 * 16), boot_.menu.place.size());
        for (size_t i = 0; i < count; ++i) boot_.menu.place[i] = in.rect();
        for (size_t i = 0; i < count; ++i) boot_.menu.down[i] = in.rect();
        for (size_t i = 0; i < count; ++i) boot_.menu.disabled[i] = in.rect();
        for (size_t i = 0; i < count; ++i) boot_.menu.lit[i] = in.rect();
    }
    // A sound in the boot data: name, channel, two words, how many times, volume twice.
    // (Games V01, 1 and 2, in their screen sounds (the menu's music, the credits' and the set-up
    // page's trial sounds), told by the package's 34-byte sound unit: a 32-byte form, the name of 10, the channel, two
    // words, a byte and its pad, the loops, a word, the volume twice and the rate.)
    const bool sound32 = recordUnits_.sound == 34;
    auto sound = [sound32](In& in) {
        BootData::ScreenSound s;
        s.name = in.name();
        s.channel = in.u16();
        if (sound32) {
            in.skip(6);
            s.loops = in.u32();
            in.skip(2);
            s.volume = in.u16();
            in.skip(6);
            return s;
        }
        in.skip(4);
        s.loops = in.u32();
        s.volume = in.u16();
        in.skip(2);
        return s;
    };
    if (const Chunk* music = findChunk(chunks, "MSND")) {
        In in(music->data);
        in.units = recordUnits_;
        boot_.menuSound = sound(in);
    }
    if (const Chunk* credits = findChunk(chunks, "CRED")) {
        In in(credits->data);
        in.units = recordUnits_;
        boot_.credits.image = in.name();
        boot_.credits.textImages.clear();
        if (has(Feature::bootSummaryWithPalette) && credits->data.size() >= 180) {
            // (Game V01: game 1's form with seven pictures of names (10 bytes each) where
            // game 1 has one; each passes through the window in three phases (see stepCreditsPass), then the next, the
            // last followed by the first again.)
            for (size_t i = 0; i < 7; ++i) boot_.credits.textImages.push_back(in.name());
            boot_.credits.textImage = boot_.credits.textImages.front();
            boot_.credits.source = in.rect();
            boot_.credits.textSource = in.rect();
            boot_.credits.window = in.rect();
            boot_.credits.windowFromZero = in.rect();
        } else if (credits->data.size() == kCreditsTextSize) {
            // The later form: the names are a text of the game's own, written into the window.
            boot_.credits.textKey = in.name();
            boot_.credits.source = in.rect();
            boot_.credits.window = in.rect();
            boot_.credits.textSource = {0, 0, boot_.credits.window.width(), 0};
        } else {
            boot_.credits.textImage = in.name();
            boot_.credits.source = in.rect();
            boot_.credits.textSource = in.rect();
            boot_.credits.window = in.rect();
            in.skip(16);  // the window's size again, from zero
        }
        boot_.credits.stepMs = std::max<uint16_t>(in.u16(), 1);
        boot_.credits.stepPixels = in.u16();
        boot_.credits.sound = sound(in);
    }
    if (const Chunk* setup = findChunk(chunks, "SET")) {
        In in(setup->data);
        in.units = recordUnits_;
        BootData::SetupScreen& s = boot_.setup;
        s.image = in.name();
        in.skip(4);  // the picture's size
        s.source = in.rect();
        in.skip(16);  // an area round the sliders
        for (Rect& r : s.track) r = in.rect();
        // (Game V01: four boxes (captions, interlaced video, the player's speech, the
        // characters' speech, its Game.INI's ClosedCaptioning, InterlacedVideo, PlayerSpeech and CharacterSpeech),
        // Done, the tick once for each box, Done's pressed look (no lit look), the knob for each slider, the runs, the
        // sounds. Games 1 and 2: the same form with three boxes (captions, the
        // player's speech, the characters' speech: ClosedCaptioning, PlayerSpeech, CharacterSpeech), game 2's with
        // Done's lit look after its pressed one. Told by the chunk's size in the 10-byte form: 288 bytes and 32 for
        // each box, and 16 more with a lit look; each game's ticks are the same rectangle.)
        bool lit = true;
        s.boxes = 2;
        if (recordUnits_.name == 10 && setup->data.size() >= 288 + 2 * 32) {
            const size_t extra = setup->data.size() - 288;
            s.boxes = std::min<size_t>(extra / 32, s.box.size());
            lit = extra % 32 >= 16;
        }
        // (Games 3 to 5: the 33-byte form of 468 bytes has three boxes, the same
        // three as games 1 and 2 (ClosedCaptioning, PlayerSpeech, CharacterSpeech), a tick for each; for what the two
        // speech boxes change in games 3 to 5's play, see BranchingConversation.)
        if (recordUnits_.name != 10 && has(Feature::setupScreenThreeBoxes) && setup->data.size() == 468) s.boxes = 3;
        // (Game 15: a fourth button, the one that opens its look page, has its place after
        // Done's, its pressed look after Done's and its lit look after Done's; it opens the look page (see
        // openLookPage).)
        const bool lookButton = has(Feature::lookPage) && setup->data.size() == 484;
        for (size_t i = 0; i < s.boxes; ++i) s.box[i] = in.rect();
        s.done = in.rect();
        if (lookButton) s.look = in.rect();
        s.tick = in.rect();
        in.skip(16 * (s.boxes - 1));  // the tick again, for the other boxes
        s.doneDown = in.rect();
        if (lookButton) s.lookDown = in.rect();
        s.doneLit = lit ? in.rect() : Rect{};
        if (lookButton) s.lookLit = in.rect();
        s.knob = in.rect();
        in.skip(32);  // the knob twice more, for the other sliders
        for (auto& run : s.run) {
            run.middleY = in.u16();
            run.left = in.u16();
            run.right = in.u16();
        }
        for (BootData::ScreenSound& trial : s.trial) trial = sound(in);
        // (Games 10 to 13: the 905-byte form goes on with the brightness part: the label's
        // part of the page's picture and its place; the button (CUIButton): its picture, its restoring picture, its
        // number, its four looks, its place twice, five words, its press time and its click sound; the slider
        // (CUISlider): its picture, its restoring picture, a word, the knob's four looks, the track's part of the
        // picture and its place, then whether the track is moved, two words on the pointer, whether the knob shows
        // pressed, the slider's direction and sense, and whether the knob is keyed.)
        if (!recordUnits_.smallSizes() && in.remaining() >= 32 + 239 + 198) {
            BootData::SetupScreen::Gamma& g = s.gamma;
            g.labelSource = in.rect();
            g.labelPlace = in.rect();
            g.buttonImage = in.name();
            in.skip(33 + 4);  // its restoring picture (the same); its number
            for (Rect& r : g.buttonLook) r = in.rect();
            g.buttonPlace = in.rect();
            in.skip(16 + 5 * 4);  // its place again; five words (the lit and pointer marks among them)
            g.buttonPressMs = in.u32();
            // (its sound in the controls' 49-byte form: the name, the channel, three words, the loops, the volume
            // twice)
            g.buttonSound.name = in.name();
            g.buttonSound.channel = in.u16();
            in.skip(6);
            g.buttonSound.loops = in.u32();
            g.buttonSound.volume = in.u16();
            in.skip(2);
            g.sliderImage = in.name();
            in.skip(33 + 4);  // its restoring picture (the same); a word
            for (Rect& r : g.knobLook) r = in.rect();
            g.trackSource = in.rect();
            g.trackPlace = in.rect();
            in.skip(5 * 4 + 4);  // the track's move, the pointer's two words, the pressed look's word; direction, sense
            g.knobKeyed = in.u32() != 0;
            g.read = !g.buttonImage.empty() && !g.sliderImage.empty() && g.trackPlace.width() > g.knobLook[0].width();
        }
    }
    // (Game 15: the boot's LDSN chunk, the look page: its background and overlay pictures, the
    // two buttons' pressed looks, their lit looks and their places, nine rows (the last the eighth again), and the two
    // fonts' numbers (the rows' and the chosen row's).)
    if (const Chunk* designs = findChunk(chunks, "LDSN"); designs && has(Feature::lookPage) && designs->data.size() >= 33 * 2 + 16 * 15 + 4) {
        In in(designs->data);
        in.units = recordUnits_;
        BootData::LookPage& l = boot_.lookPage;
        l.background = in.name();
        l.overlay = in.name();
        for (Rect& r : l.down) r = in.rect();
        for (Rect& r : l.lit) r = in.rect();
        for (Rect& r : l.place) r = in.rect();
        for (Rect& r : l.rows) r = in.rect();
        l.font = in.u16();
        l.chosenFont = in.u16();
        // (its buttons' press time: the summary's word at 646, where the original's copy of the summary holds it)
        if (const Chunk* summary = findChunk(chunks, "BSUM"); summary && summary->data.size() >= 648) {
            l.pressMs = uint16_t(summary->data[646] | (summary->data[647] << 8));
        }
        l.read = !l.background.empty();
    }
    if (const Chunk* help = findChunk(chunks, "HELP")) {
        In in(help->data);
        in.units = recordUnits_;
        boot_.help.image = in.name();
        in.skip(4);  // the picture's size
        boot_.help.source = in.rect();
        if (in.remaining() < 3 * 16) {
            // (Game 1's 46-byte form: after the source, two rectangles of four 16-bit words,
            // the Done button's place and its pressed look; it has no lit look. Game V01's, the
            // same.)
            boot_.help.done = in.rect16();
            boot_.help.doneDown = in.rect16();
        } else {
            boot_.help.done = in.rect();
            boot_.help.doneDown = in.rect();
            boot_.help.doneLit = in.rect();
        }
    }
}

std::string Engine::screenName() const {
    if (startupActive_ || launcherOpen_) return "logo";
    return screen_now_ == Screen::Menu ? "menu" : screen_now_ == Screen::Help ? "help" : screen_now_ == Screen::Credits ? "credits"
           : screen_now_ == Screen::Setup ? "setup" : screen_now_ == Screen::Notebook ? "notebook"
           : screen_now_ == Screen::Phone ? "phone" : screen_now_ == Screen::LoadSave ? "loadsave"
           : screen_now_ == Screen::Query ? "query" : "game";
}

void Engine::openScreen(Screen screen) {
    if (screen == Screen::Setup && modern()) {
        settingsAsked_ = true;  // the platform's own settings are opened instead (see takeSettingsAsked)
        return;
    }
    if (screen == Screen::Menu && (boot_.menu.image.empty() || !resources_.has(boot_.menu.image))) return;
    if (screen == Screen::Help && (boot_.help.image.empty() || !resources_.has(boot_.help.image))) return;
    if (screen == Screen::Credits && (boot_.credits.image.empty() || !resources_.has(boot_.credits.image))) return;
    if (screen == Screen::Setup && (boot_.setup.image.empty() || !resources_.has(boot_.setup.image))) return;
    if (screen == Screen::LoadSave && (boot_.loadSave.image.empty() || !resources_.has(boot_.loadSave.image))) return;
    for (int k = 0; k < Mixer::kKinds; ++k) mixer_.stop(kScreenChannel + 1 + k);  // a trial sound still playing
    sliderHeld_ = -1;
    if (screen_now_ == Screen::Setup && screen != Screen::Setup) leaveSetupShares();
    if (screen == Screen::Setup) {
        for (int k = 0; k < Mixer::kKinds; ++k) setupShares_[size_t(k)] = mixer_.kindShare(Mixer::Kind(k));
    }
    lookPageOpen_ = false;
    if (screen == Screen::Setup) openGamma();
    buttonPress_ = ButtonPress{};
    // (Game 16: the menu opening stops channels 0 to 13.)
    if (has(Feature::menuStopsChannels) && screen == Screen::Menu && screen_now_ == Screen::Game) {
        for (int c = 0; c < kSceneSoundChannels; ++c) mixer_.stop(c);
    }
    // The game stands still behind a screen, and its sounds wait where they are.
    if (screen_now_ == Screen::Game) mixer_.holdBelow(kScreenChannel);
    if (screen_now_ == Screen::Game) putStormBack();  // (game V01: play left, the storm's kept entries put back)
    if (has(Feature::screensClearFigures)) cheatFigures_ = false;  // (game V01: each of its screens clears the figures' mark as it opens)
    if (screen == Screen::Help) helpCameFrom_ = screen_now_;
    if (screen == Screen::Credits) creditsCameFrom_ = screen_now_;
    screen_now_ = screen;
    const std::string& image = screen == Screen::Menu ? boot_.menu.image : screen == Screen::Help ? boot_.help.image
                               : screen == Screen::Setup ? boot_.setup.image
                               : screen == Screen::LoadSave ? boot_.loadSave.image
                               : screen == Screen::Query ? boot_.query[queryDialog(queryFor_)].image : boot_.credits.image;
    screenPicture_ = resources_.image(image);
    // (Game V01: the load and save screen's picture is keyed by the summary's see-through
    // index (word 440) as it is loaded, and a pressed look is copied from it keyed; the picture itself, plain.)
    pressSheet_ = has(Feature::loadSaveKeyedPicture) && screen == Screen::LoadSave ? resources_.imageKeyedByIndex(image, boot_.keyColorIndex) : nullptr;
    if (screen == Screen::Menu) playScreenSound(boot_.menuSound);
    // (Games 1 and 2: the set-up page's opening stops the menu's music and
    // starts its three trial sounds together, each with the loops its data gives. Their sound library plays a sound
    // once only when its loops are 1 and otherwise repeats it until it is stopped (the data gives 0), so the three play
    // on while the page is up, the sliders changing their loudness as they play; leaving the page stops them. Games 3
    // to 15 the same, in their set-up pages (the page's opening state starts the three, after the
    // menu music's channel is let go; its leaving state stops them; the sliders and boxes play none of them); every
    // one of their trial sounds has loops 0.)
    if (screen == Screen::Setup && has(Feature::trialSoundsAtOpening)) {
        mixer_.stop(kScreenChannel);
        screenSoundPlaying_.clear();
        for (int k = 0; k < 3; ++k) {
            const BootData::ScreenSound& trial = boot_.setup.trial[size_t(k)];
            if (trial.name.empty() || lowerAscii(trial.name) == "no sound") continue;
            try {
                if (std::shared_ptr<const Sound> decoded = resources_.sound(trial.name)) {
                    // (Games 3 to 15: each trial channel is loaded with its loops and mode
                    // 1, so it repeats until stopped when its loops are 0, as every one's are, and plays once
                    // otherwise; see bufferLoops.)
                    const uint32_t loops = mixer_.law() == Mixer::kBuffer ? bufferLoops(trial.loops) : trial.loops == 1 ? 1 : 0;
                    mixer_.play(kScreenChannel + 1 + k, decoded, loops, trial.volume);
                }
            } catch (const Error& ex) {
                log("sound " + trial.name + " could not be decoded: " + ex.what());
            }
        }
    }
    if (screen == Screen::Credits) {
        creditsPage_ = 0;
        creditsText_ = resources_.has(boot_.credits.textImage) ? resources_.image(boot_.credits.textImage) : nullptr;
        const std::string names = boot_.credits.textKey.empty() ? "" : text(boot_.credits.textKey);
        if (!creditsText_ && !names.empty() && fonts_.count() > 0) {
            // (Written in the first font, wrapped to the window, as the text's own marks say; the original's
            // own way of writing it has not been compared.)
            int32_t used = 0;
            creditsText_ = std::make_shared<Surface>(fonts_.render(0, names, boot_.credits.window.width(), 0, 0, 0, used));
        }
        creditsMs_ = 0;
        // (Game V01: the first step is due a step's time after the screen opens; the first
        // picture is set going at once.)
        if (has(Feature::creditsScroll) && !boot_.credits.textImages.empty()) {
            creditsPage_ = boot_.credits.textImages.size() - 1;
            beginCreditsPage();
            creditsPass_.nextMs = boot_.credits.stepMs;
        }
        if (creditsText_) log("credits: the names are " + std::to_string(creditsText_->height) + " pixels tall");
        playScreenSound(boot_.credits.sound);
    }
    log("screen: " + screenName());
}

// Starts a screen's sound, unless it is the one already playing (coming back from the help page).
void Engine::playScreenSound(const BootData::ScreenSound& sound) {
    if (sound.name == screenSoundPlaying_ && mixer_.playing(kScreenChannel)) return;
    mixer_.stop(kScreenChannel);
    screenSoundPlaying_.clear();
    if (sound.name.empty() || lowerAscii(sound.name) == "no sound") return;
    try {
        if (std::shared_ptr<const Sound> decoded = resources_.sound(sound.name)) {
            mixer_.play(kScreenChannel, decoded, bufferLoops(sound.loops), sound.volume);
            screenSoundPlaying_ = sound.name;
        }
    } catch (const Error& ex) {
        log("sound " + sound.name + " could not be decoded: " + ex.what());
    }
}

// The game's own settings file, as it was installed, gives the loudness of each kind of sound
// and whether captions show, until the player chooses otherwise. Every game from the first to
// the last keeps these under the same four names.
void Engine::loadDefaultSettings() {
    Settings s;
    for (const std::string& path : package_->list("config")) {
        if (path.size() < 4 || lowerAscii(path.substr(path.size() - 4)) != ".ini") continue;
        const Bytes bytes = package_->open(path)->readAll();
        std::istringstream lines(std::string(bytes.begin(), bytes.end()));
        std::string line;
        while (std::getline(lines, line)) {
            const size_t equals = line.find('=');
            if (equals == std::string::npos) continue;
            const std::string key = line.substr(0, equals);
            const int value = std::atoi(line.c_str() + equals + 1);
            if (key == "VoiceMasterVolume") s.volume[0] = uint32_t(std::max(value, 0));
            if (key == "MusicMasterVolume") s.volume[1] = uint32_t(std::max(value, 0));
            if (key == "SpecialEffectsMasterVolume") s.volume[2] = uint32_t(std::max(value, 0));
            if (key == "ClosedCaptioning") s.closedCaptions = value != 0;
            if (key == "AutoMove") s.autoMove = value != 0;
            // (Games V01 and 1 to 5: the set-up page's other boxes.)
            if (key == "InterlacedVideo") s.interlacedVideo = value != 0;
            if (key == "PlayerSpeech") s.playerSpeech = value != 0;
            if (key == "CharacterSpeech") s.characterSpeech = value != 0;
            // (Game 18: the text size in thousandths, 1000 when none is kept.)
            if (key == "FontScale") s.fontScale = uint32_t(std::max(value, 1));
            // (Games 10 to 13: the gamma slider allowed, and its value.)
            if (key == "EnableGamma") s.enableGamma = value != 0;
            if (key == "GammaAdjustment") s.gamma = uint32_t(std::max(value, 0));
            if (key == "MinGammaAdjustment") gammaRange_[0] = value;
            if (key == "MaxGammaAdjustment") gammaRange_[1] = value;
            if (key == "CenterGammaAdjustment") gammaRange_[2] = value;
            // (Game 12: the farthest the pointer goes across and down in one frame.)
            if (key == "MaxXAxisTravelPerMove") pointerTravelX_ = value;
            if (key == "MaxYAxisTravelPerMove") pointerTravelY_ = value;
        }
    }
    setSettings(s);
    checkGammaRange();
}

void Engine::setSettings(const Settings& settings) {
    const bool rescale = settings.fontScale != settings_.fontScale;
    settings_ = settings;
    if (rescale) applyTextScale();
    for (int k = 0; k < Mixer::kKinds; ++k) {
        settings_.volume[size_t(k)] = std::min<uint32_t>(settings_.volume[size_t(k)], 100);
        mixer_.setKindVolume(Mixer::Kind(k), settings_.volume[size_t(k)]);
    }
}

// Games 1, 2 and V01: leaving the set-up page re-sets each kind's share from its share times
// 100.0, cut, through the kind's own setter (games 1 and 2: that word times 0.01 as a single; V01: over 100.0, a
// single), which is also the word the set-up file keeps; so a share whose single falls short of its word (29 in games 1
// and 2: 0.28999999) comes back one lower at each leaving, the sliders untouched or not. The
// trial sounds' own shares go.
// That drift is a per-game setting (DD-032; setSetupDrift): on, the share is cut as the games
// cut it; off (the default), it is taken to the nearest whole number, so a setting the player leaves alone stays.
void Engine::leaveSetupShares() {
    const bool sos = mixer_.law() == Mixer::kSos;
    if (!sos && mixer_.law() != Mixer::kDws) return;
    for (int k = 0; k < Mixer::kKinds; ++k) {
        const double hundred = double(setupShares_[size_t(k)]) * 100.0;
        const uint32_t word = uint32_t(int64_t(setupDrift_ ? hundred : std::floor(hundred + 0.5)));
        float share = sos ? float(double(word) * double(0.01f)) : float(double(word) / 100.0);
        if (!(share < 1.0f)) share = 1.0f;
        if (!(share > 0.0f)) share = 0.0f;
        settings_.volume[size_t(k)] = std::min<uint32_t>(word, 100);
        mixer_.setKindVolume(Mixer::Kind(k), settings_.volume[size_t(k)]);
        mixer_.setKindShare(Mixer::Kind(k), share, settings_.volume[size_t(k)]);
        mixer_.setChannelShare(kScreenChannel + 1 + k, -1);
        log("set-up left: kind " + std::to_string(k) + " share " + std::to_string(setupShares_[size_t(k)]) + " -> word " +
            std::to_string(word));
    }
}

void Engine::closeScreen() {
    // (The set-up page's leaving stops its trial sounds, wherever it goes: see openScreen.)
    if (screen_now_ == Screen::Setup) {
        leaveSetupShares();
        for (int k = 0; k < Mixer::kKinds; ++k) mixer_.stop(kScreenChannel + 1 + k);
    }
    lookPageOpen_ = false;
    screen_now_ = Screen::Game;
    screenPicture_.reset();
    creditsText_.reset();
    mixer_.stop(kScreenChannel);
    screenSoundPlaying_.clear();
    mixer_.holdBelow(0);
    if (has(Feature::returnToPlayRestores)) returnToPlay();  // (game V01: play goes on, its palettes and storm set again; engine_palette.cpp)
    log("screen: game");
}

// Follows the original: the special scene numbers 9995 to 9998 switch an icon off everywhere,
// back to its ranges, on everywhere, and back again; any other pair is a range of scenes to
// add or take away. At most 50 ranges are kept, the oldest dropped first.
//
// (Game 15: each character has a bar of its own, and the record names whose bar it changes, 9
// the one played; the opening does not look at the character. A character's bar is put back to its start each time
// that character becomes the one played (see changePlayerCharacter), so a change to the bar of one not being played
// is never seen: it is not kept here.)
void Engine::controlBarIcon(uint16_t icon, uint8_t command, bool add, uint16_t first, uint16_t last, uint8_t character) {
    constexpr uint16_t kOffEverywhere = 9995, kOffNoMore = 9996, kOnEverywhere = 9997, kOnNoMore = 9998;
    constexpr size_t kMostRanges = 50;
    if (icon >= icons_.size()) return;
    if (has(Feature::iconsPerCharacter) && command != 1 && character != kPlayingCharacter && character != player_) {
        log("bar icon " + std::to_string(icon) + ": the change is to character " + std::to_string(character) + "'s bar, not the one played");
        return;
    }
    IconState& state = icons_[icon];
    auto either = [&](uint16_t n) { return first == n || last == n; };
    if (command == 1) {
        // Open the icon's pop-up now.
        // (Games 10 to 15: with the inventory, notebook or phone pop-up up, the
        // record's opening of one of the other two closes the one up first (its own close) and then opens; asked for
        // the one already up, or while the conversation's pop-up is up (from its record's start to its end), it does
        // nothing. A record's opening that goes on is only asked: the bar's request set, and the next step's start
        // makes it (openAskedBarIcon); until then a further record's opening is refused.)
        if (has(Feature::barOpeningAsked) && (icon == kInventoryButton || icon == kNotebookButton || icon == kPhoneButton)) {
            const bool inventoryUp = inventoryOpen_, notebookUp = screen_now_ == Screen::Notebook, phoneUp = screen_now_ == Screen::Phone;
            if (barOpenAsked_.asked || conversationRecordRunning() || (icon == kInventoryButton && inventoryUp) ||
                (icon == kNotebookButton && notebookUp) || (icon == kPhoneButton && phoneUp)) {
                log("bar icon " + std::to_string(icon) + ": its opening is refused while a pop-up is up");
                return;
            }
            if (inventoryUp) inventoryOpen_ = false;
            if (notebookUp) closeNotebook();
            if (phoneUp) phone_.close(*this);
            barOpenAsked_ = {true, icon, first};
            return;
        }
        openBarIcon(icon, first);
    } else if (add && either(kOffEverywhere)) {
        state.rule = IconRule::Off;
    } else if (add && state.rule == IconRule::Off && either(kOffNoMore)) {
        state.rule = IconRule::ByRanges;
    } else if (!add && either(kOnEverywhere)) {
        state.rule = IconRule::On;
    } else if (!add && state.rule == IconRule::On && either(kOnNoMore)) {
        state.rule = IconRule::ByRanges;
    } else {
        const auto found = std::find(state.offIn.begin(), state.offIn.end(), std::make_pair(first, last));
        state.remark.resize(state.offIn.size(), 13);
        if (add && found == state.offIn.end()) {
            if (state.offIn.size() >= kMostRanges) {
                state.offIn.erase(state.offIn.begin());
                state.remark.erase(state.remark.begin());
            }
            state.offIn.emplace_back(first, last);
            state.remark.push_back(command);
        } else if (!add && found != state.offIn.end()) {
            state.remark.erase(state.remark.begin() + (found - state.offIn.begin()));
            state.offIn.erase(found);
        }
    }
}

// (Games 10 to 15) An opening a record asked, made as the next step begins.
void Engine::openAskedBarIcon() {
    if (!barOpenAsked_.asked) return;
    const BarOpenAsked asked = barOpenAsked_;
    barOpenAsked_ = {};
    openBarIcon(asked.icon, asked.first);
}

// A bar icon's pop-up opened by a record.
void Engine::openBarIcon(uint16_t icon, uint16_t first) {
    if (icon == kInventoryButton) {
        inventoryOpen_ = true;
        iconNews_[kInventoryButton] = 0;
    } else if (icon == kNotebookButton) {
        openNotebook();
    } else if (icon == kPhoneButton) {
        // With a scene named, the phone comes up with a call to that scene already ringing.
        if (!phoneBuilt_) log("bar icon 3: the phone of this game is not built yet");
        else if (first != kNoScene) phone_.openWithCall(*this, first);
        else openPhone();
    } else {
        log("bar icon " + std::to_string(icon) + ": its pop-up is not built yet");
    }
}

bool Engine::barIconOff(uint32_t icon) const {
    if (icon >= icons_.size()) return false;
    const IconState& state = icons_[icon];
    if (state.rule != IconRule::ByRanges) return state.rule == IconRule::Off;
    for (const auto& [first, last] : state.offIn) {
        if (current_.scene >= first && current_.scene <= last) return true;
    }
    return false;
}

// A click on an icon that is switched off, as in the original. The record that switched it off for
// the scene showing says what is heard: 10, 11 or 12 the icon's first, second or third remark, 13
// nothing; any other value one of the three by chance. A remark with no name is not played. With no
// such record (the icon off everywhere) nothing is heard.
void Engine::clickOffIcon(const BarButton& button) {
    if (button.id >= icons_.size()) return;
    const IconState& state = icons_[button.id];
    uint8_t how = 13;
    for (size_t i = 0; i < state.offIn.size(); ++i) {
        if (current_.scene >= state.offIn[i].first && current_.scene <= state.offIn[i].second) {
            how = i < state.remark.size() ? state.remark[i] : 13;
            break;
        }
    }
    const auto named = [&](size_t n) { return !button.remark[n].empty() && lowerAscii(button.remark[n]) != "no sound"; };
    int pick = -1;
    if (how >= 10 && how <= 12) {
        if (named(size_t(how - 10))) pick = how - 10;
    } else if (how != 13) {
        // by chance, trying again until a remark with a name comes up; an empty first remark ends it
        for (int tries = 0; tries < 64 && pick < 0; ++tries) {
            const size_t n = krol::UniformInt<size_t>(0, 2)(random_);
            if (named(n)) pick = int(n);
            else if (n == 0) break;
        }
    }
    if (pick < 0) return;
    log("bar icon " + std::to_string(button.id) + " is switched off: remark " + button.remark[size_t(pick)]);
    playSound(button.remark[size_t(pick)], button.remarkChannel, 1, button.remarkVolume);
}

void Engine::openStartMenu(bool canContinue) {
    // (Game V01: the title's launcher comes first, once; see openLauncher.)
    if (has(Feature::launcher) && !launcherSeen_ && openLauncher(canContinue)) return;
    gameUnderWay_ = canContinue;
    // (Games 1 to 17: the start-up screens come first; see beginStartupStep.)
    if (!startupSteps_.empty()) {
        startupActive_ = true;
        startupCanContinue_ = canContinue;
        startupAt_ = 0;
        beginStartupStep();
        log("start-up screens");
        return;
    }
    openScreen(Screen::Menu);
}

// ── the start-up screens ───────────────────────────────────────────────

// (Games 1 to 15: the partner's logo, its
// picture and its film both at PLGO's point, then the company's logo, the menu's music begun on its channel if it is
// not playing already. A logo with a film ends when the film has reached its last frame (no 4 s rule); one without,
// after 4000 ms; either while the left button is held. At the end of the partner's logo (the company's in games 1
// and 2) the keys held are read: N with D, N with C. Games 16 and 17: their two logos, LG0's and LG1's, each picture
// and film at its chunk's point, each ended at once by a click and the keys read at each one's end. The company logo
// is drawn from the screen's top-left corner. A logo's sound (its chunk's, see the boot) is begun on its channel
// with the film's first frame; in games 3 to 15 the logo then also waits for the sound to end. Every packaged chunk
// names none.
void Engine::beginStartupStep() {
    StartupStep& step = startupSteps_[startupAt_];
    step.soundBegun = false;
    startupMs_ = 0;
    startupPicture_.reset();
    startupFilm_.reset();
    startupFrame_ = Surface();
    try {
        // (Game V01: the logo screen puts the logo picture's whole palette in force first.)
        if (has(Feature::logoPalette) && step.company && !step.picture.empty()) resources_.applyPalette(step.picture, 0, 256);
        if (!step.picture.empty() && resources_.has(step.picture)) startupPicture_ = resources_.image(step.picture);
        if (!step.film.empty() && resources_.hasVideo(step.film)) startupFilm_ = resources_.video(step.film);
    } catch (const Error& ex) {
        log(std::string("start-up screen could not be shown: ") + ex.what());
    }
    if (step.company) playScreenSound(boot_.menuSound);
}

void Engine::tickStartup(uint32_t deltaMs) {
    startupMs_ += deltaMs;
    const bool clicked = pointerWasDown_ && !pointerDown_;
    pointerWasDown_ = pointerDown_;
    // (Game V01: its logo is held 167 seconds, unless the left button is down before.)
    uint32_t lasts = has(Feature::logoHeldLong) ? 167000 : 4000;
    if (startupFilm_) {
        const uint32_t each = std::max<uint32_t>(startupFilm_->frameTimeMs(), 1);
        if (startupFilm_->frameCount() > 0) lasts = startupFilm_->frameCount() * each;
        const uint32_t frame = std::min(startupMs_ / each, startupFilm_->frameCount() > 0 ? startupFilm_->frameCount() - 1 : 0);
        try {
            if (drawing_ && startupFilm_->frameCount() > 0) startupFrame_ = toSurface(startupFilm_->frame(frame), false);
        } catch (const Error& ex) {
            log(std::string("start-up film frame could not be decoded: ") + ex.what());
            startupFilm_.reset();
        }
    }
    StartupStep& running = startupSteps_[startupAt_];
    if (startupFilm_ && !running.soundBegun && !running.sound.empty()) {
        running.soundBegun = true;
        playSound(running.sound, running.soundChannel, running.soundLoops, running.soundVolume);
    }
    const bool soundOn = startupFilm_ && running.waitsForSound && running.soundBegun && mixer_.playing(running.soundChannel);
    if ((startupMs_ < lasts || soundOn) && !(running.click ? clicked : pointerDown_)) {
        render();
        return;
    }
    // (Game V01: V in place of N, at its logo's end: V with D a new game, V with C the cheat
    // file's game (the one its cheat sheet's Save Cheat Settings keeps) or, with none, a new game; neither turns
    // developer mode on.)
    if (startupSteps_[startupAt_].keys && keysHeld_[has(Feature::developerKeyV) ? 'V' : 'N']) {
        if (keysHeld_['D']) {
            endStartup(1);
            return;
        }
        if (keysHeld_['C']) {
            endStartup(2);
            return;
        }
    }
    // (Games 16 and 17: with the INI's DebugOutput set, C alone at
    // the splash loads the cheat game. In the original DebugOutput is the makers' developer word, a hidden INI setting
    // (0 as shipped) that also lets the original's error routine show its message (see programErrorBox); here the
    // setting is a hidden one of Krolmeister's own, off unless a player turns it on (setDebugOutput). C alone with it
    // takes N with C's own path in both games: the same load and cheat mode turned on with it.)
    if (debugOutput_ && has(Feature::debugStartKeyC) && startupSteps_[startupAt_].keys && keysHeld_['C']) {
        log("DebugOutput: C alone at the splash");
        endStartup(2);
        return;
    }
    if (++startupAt_ < startupSteps_.size()) {
        beginStartupStep();
        render();
        return;
    }
    endStartup(0);
}

// (No keys: the main menu (games 16 and 17: their own start, the panels'). N with D: a new
// game at once, the menu passed by; N with C: the cheat file read into the cheat buffer, the game reset and the
// buffer applied, so play begins at the file's scene (Restart is set by the reset), or a new game when there is no
// file. Both turn developer mode on in games 6 to 17 (with C, only when the file is there), never in 1 to 5. Games
// 16 and 17: N with D goes on to the start-up scene with cheat mode on; N with C loads the cheat game, else a new
// game.)
void Engine::endStartup(int keys) {
    startupActive_ = false;
    startupSteps_.clear();
    startupPicture_.reset();
    startupFilm_.reset();
    startupFrame_ = Surface();
    const bool turnsOn = has(Feature::startKeysTurnOn);
    if (keys == 0) {
        if (has(Feature::startKeysOpenMenu)) openScreen(Screen::Menu);
        log("start-up screens: done");
        return;
    }
    if (has(Feature::startKeysCheatMode)) {
        cheatMode_ = true;
        if (keys == 2) {
            if (has(Feature::startKeysLoadCheatSave)) loadNamed(kCheatSave);
            else if (loadCheatFile()) applyCheatBuffer();
        }
        log(keys == 1 ? "start-up keys N and D: cheat mode on" : "start-up keys N and C: the cheat game, cheat mode on");
        return;
    }
    mixer_.stop(kScreenChannel);
    screenSoundPlaying_.clear();
    if (keys == 2 && loadCheatFile()) {
        startNewGame();
        cheatBuffer_.restart = true;
        applyCheatBuffer();
        if (turnsOn) cheatMode_ = true;
        log("start-up keys N and C: the cheat file applied");
        return;
    }
    startNewGame();
    if (keys == 1 && turnsOn) cheatMode_ = true;
    log(keys == 1 ? "start-up keys N and D: a new game" : "start-up keys N and C: no cheat file, a new game");
}

void Engine::renderStartup() {
    Surface& out = panels_.loaded() ? panelScreen_ : screen_;
    fill(out, out.bounds(), rgb(0, 0, 0));
    const StartupStep* step = startupAt_ < startupSteps_.size() ? &startupSteps_[startupAt_] : nullptr;
    const auto centered = [&](const Surface& s) {
        // (Game 17, in its splash drawing: the picture, or the film, fitted to the screen at one
        // scale both ways, the smaller of the screen's width over its own and the screen's height over its own, and
        // centered by what is left over; its setting-up refuses a point other than (0, 0). Game 16's draws each at its
        // point, its own size, as built below.)
        if (has(Feature::figuresCentered) && s.width > 0 && s.height > 0) {
            const double scale = std::min(double(out.width) / s.width, double(out.height) / s.height);
            const int32_t w = int32_t(s.width * scale + 0.5), h = int32_t(s.height * scale + 0.5);
            const Surface fitted = w == s.width && h == s.height ? s : scaledSurface(s, w, h);
            blit(out, (out.width - w) / 2, (out.height - h) / 2, fitted, fitted.bounds(), out.bounds());
            return;
        }
        // (The company logo from its top-left at the screen's (0, 0), cut to the screen.)
        if (step && (step->placed || step->company)) blit(out, step->x, step->y, s, s.bounds(), out.bounds());
        else blit(out, (out.width - s.width) / 2, (out.height - s.height) / 2, s, s.bounds(), out.bounds());
    };
    if (startupPicture_) centered(*startupPicture_);
    if (startupFrame_.width > 0) centered(startupFrame_);
    if (pointerShown_) withoutPointer_ = screen();
}

void Engine::menuDo(const std::string& what, const std::string& name) {
    if (launcherOpen_) {
        // (Game V01: the platform's own menu acting stands for the launcher's first choice, the game.)
        stopLauncherClip();
        launcherOpen_ = false;
        openStartMenu(launcherCanContinue_);
    }
    if (startupActive_) endStartup(0);  // (the platform's own menu acting stands for the click that ends them)
    if (panelMenu_) {
        // (Game 16: the modern view's own menu stands in for the game's, which is in its panels.)
        if (what == "continue" || what == "new" || what == "load" || what == "second") {
            panelMenu_ = false;
            mixer_.holdBelow(0);
        }
        if (what == "new") startNewGame();
        else if (what == "load") {
            saveName_ = name;
            loadNamed();
        } else if (what == "second" && !secondChance_.empty()) {
            const Bytes kept = secondChance_;
            restore(kept);
        } else if (what == "save" && !name.empty()) {
            if (writeSave(name)) unsaved_ = false;
        } else if (what == "exit") {
            quitAsked_ = true;
        }
        return;
    }
    if (screen_now_ != Screen::Menu) return;
    if (what == "continue") {
        if (gameUnderWay_) closeScreen();
    } else if (what == "new") {
        startNewGame();
    } else if (what == "second") {
        if (secondChance_.empty()) return;
        const Bytes kept = secondChance_;
        closeScreen();
        restore(kept);
        gameUnderWay_ = true;
        log("second chance: taken");
    } else if (what == "load") {
        saveName_ = name;
        loadNamed();
    } else if (what == "save") {
        if (!gameUnderWay_ || name.empty()) return;
        if (writeSave(name)) unsaved_ = false;
    } else if (what == "help") {
        openScreen(Screen::Help);
    } else if (what == "credits") {
        openScreen(Screen::Credits);
    } else if (what == "more") {
        if (!menuButtonWorks(kMenuMore)) return;
        openMorePages();
    } else if (what == "exit") {
        quitAsked_ = true;
    }
}

// As the original: a game under way is kept aside, and the pages begin at their scene; back at the menu the kept game
// is brought back (see tickScreen). (Games 6 to 9: the button keeps the game under way in the continue file, the one
// Second Chance loads, and starts a new game whose first scene is the summary's "more" scene (see start); the game is
// not marked under way, and the menu brings the kept game back as it opens. The other games change to the "more" scene
// with the game's state as it is.)
void Engine::openMorePages() {
    if (gameUnderWay_ && !morePages_) {
        keptForMore_ = save();
        if (has(Feature::morePages)) secondChance_ = keptForMore_;
    }
    morePages_ = true;
    closeScreen();
    loading_ = false;  // the pages take the place of any scene still waiting to load (the first, at a fresh start)
    if (has(Feature::morePages)) start();
    else changeScene(boot_.moreScene);
    log("more: the pages begin");
}

// Which of the menu's buttons do something now. The others show in their disabled look:
// those whose screen the game's data does not have, and "Continue Game" when there is no game to go back to.
bool Engine::menuButtonWorks(size_t button) const {
    if (button == kMenuContinue) return gameUnderWay_;
    if (button == kMenuSecondChance) return !secondChance_.empty();
    if (button == kMenuLoadSave) return !boot_.loadSave.image.empty() && resources_.has(boot_.loadSave.image);
    if (button == kMenuSetup) return !boot_.setup.image.empty() && resources_.has(boot_.setup.image);
    if (button == kMenuCredits) return !boot_.credits.image.empty() && resources_.has(boot_.credits.image);
    if (button == kMenuMore) return boot_.moreScene.scene != kNoScene && resources_.has("S" + std::to_string(boot_.moreScene.scene));
    return button == kMenuNewGame || button == kMenuHelp || button == kMenuExit;
}

// (Game V01) The next picture of names set going: the page after the last (the seventh
// followed by the first), its picture copied keyed by the summary's see-through index; its first two rows shown on the
// window's last two (the window's width, from the window's size from zero), coming in.
void Engine::beginCreditsPage() {
    const BootData::CreditsScreen& c = boot_.credits;
    if (c.textImages.empty()) return;
    creditsPage_ = (creditsPage_ + 1) % c.textImages.size();
    const std::string& name = c.textImages[creditsPage_];
    creditsText_ = nullptr;
    try {
        if (resources_.has(name)) creditsText_ = resources_.imageKeyedByIndex(name, boot_.keyColorIndex);
    } catch (const Error& ex) {
        log("credits: the picture " + name + " could not be read: " + ex.what());
    }
    CreditsPass& p = creditsPass_;
    p.source = Rect{c.windowFromZero.left, 0, c.windowFromZero.right, 1};
    p.place = Rect{c.window.left, c.window.bottom - 1, c.window.right, c.window.bottom};
    p.phase = 0;
}

// (Game V01) One step of the names' pass, each by the step's pixels: coming in, the part shown
// grows down the picture and up the window until it is the window's height (the window's size from zero) and fills it;
// passing, it moves down the picture until it reaches the picture's foot; going out, its top moves down the picture and
// the place's foot up the window, until two rows of the picture are left, when the next picture is set going. The
// rectangles take in their right column and bottom row; the picture's foot is its last row.
void Engine::stepCreditsPass() {
    const BootData::CreditsScreen& c = boot_.credits;
    CreditsPass& p = creditsPass_;
    const int32_t step = int32_t(c.stepPixels);
    const int32_t foot = creditsText_ ? creditsText_->height - 1 : 0;
    if (p.phase == 0) {
        p.source.bottom += step;
        if (p.source.bottom > c.windowFromZero.bottom) {
            p.source.bottom = c.windowFromZero.bottom;
            p.phase = 1;
        }
        p.place.top -= step;
        if (p.place.top < c.window.top) p.place.top = c.window.top;
    } else if (p.phase == 1) {
        p.source.bottom += step;
        p.source.top += step;
        if (p.source.bottom > foot) {
            p.source.bottom = foot;
            p.source.top = foot - (c.windowFromZero.bottom - c.windowFromZero.top);
            p.phase = 2;
        }
    } else {
        p.source.top += step;
        if (foot - 1 <= p.source.top) {
            beginCreditsPage();
            return;
        }
        p.place.bottom -= step;
    }
}

// One frame of a screen: the pointer over its buttons, a click, and the picture.
void Engine::tickScreen(uint32_t deltaMs) {
    if (screen_now_ == Screen::Menu && morePages_) {
        // Back at the menu from the "more" pages: the game that was under way is brought back, as
        // the original does when its menu starts.
        morePages_ = false;
        if (!keptForMore_.empty()) {
            const Bytes kept = std::move(keptForMore_);
            keptForMore_.clear();
            const bool wasUnsaved = unsaved_;
            restore(kept);
            unsaved_ = wasUnsaved;
            mixer_.holdBelow(kScreenChannel);
            log("more: the pages are over; the game is as it was");
        }
    }
    const bool released = pointerWasDown_ && !pointerDown_;
    const bool pressedNow = pointerDown_ && !pointerWasDown_;
    pointerWasDown_ = pointerDown_;
    rightWasDown_ = rightDown_;
    pointerKind_ = pointerArrow();
    pointerItem_ = -1;
    pointerOver_ = false;
    if (modern() && screen_now_ == Screen::Query) return;  // the platform asks; see answerQuestion
    if (screenPicture_) {
        const Rect& source = screen_now_ == Screen::Menu ? boot_.menu.source : screen_now_ == Screen::Help ? boot_.help.source
                             : screen_now_ == Screen::Setup ? boot_.setup.source
                             : screen_now_ == Screen::LoadSave ? screen_.bounds()
                             : screen_now_ == Screen::Query ? boot_.query[queryDialog(queryFor_)].source : boot_.credits.source;
        blit(screen_, 0, 0, *screenPicture_, source, screen_.bounds());
    }
    if (screen_now_ == Screen::LoadSave) {
        tickLoadSave(deltaMs, released);
        renderPointer();
        return;
    }
    if (screen_now_ == Screen::Query) {
        tickQuery(released);
        renderPointer();
        return;
    }
    auto button = [&](const Rect& place, const Rect& down, const Rect& lit) {
        if (!place.contains(pointerX_, pointerY_)) return false;
        pointerOver_ = true;
        if (screenPicture_) blit(screen_, place.left, place.top, *screenPicture_, pointerDown_ ? down : lit, screen_.bounds());
        return released;
    };
    if (screen_now_ == Screen::Setup && lookPageOpen_) {
        tickLookPage(deltaMs, released);
        renderPointer();
        return;
    }
    if (screen_now_ == Screen::Setup) {
        const BootData::SetupScreen& s = boot_.setup;
        Settings now = settings_;
        for (int k = 0; k < 3; ++k) {
            // A slider: the knob goes where the pointer is while it is held, and letting go
            // plays a sound of that kind to hear the result.
            // As in the original, the knob's middle runs between the two places the data gives.
            const Rect& track = s.track[size_t(k)];
            const auto& run = s.run[size_t(k)];
            const int32_t travel = std::max(run.right - run.left, 1);
            // (Games 1, 2 and V01: the slider moves the kind's share itself, a single: held,
            // each move of the pointer adds the move over the run's width; let go over the track, the share is the
            // pointer's place from the track's left over that width; each held to 0..1; only the trial sound's own
            // loudness follows it until the page is left (see leaveSetupShares); the knob's middle is the run's left
            // plus the width times the share, cut.)
            const bool shares = mixer_.law() == Mixer::kSos || mixer_.law() == Mixer::kDws;
            const auto hold = [](float x) { return !(x > 0.0f) ? 0.0f : !(x < 1.0f) ? 1.0f : x; };
            float& share = setupShares_[size_t(k)];
            if (pressedNow && track.contains(pointerX_, pointerY_)) {
                sliderHeld_ = k;
                setupLastX_ = pointerX_;
            }
            if (sliderHeld_ == k) {
                const int32_t along = std::max(0, std::min(pointerX_ - run.left, travel));
                if (!shares) now.volume[size_t(k)] = uint32_t(along * 100 / travel);
                if (shares && pointerDown_ && pointerX_ != setupLastX_) {
                    share = hold(float(double(share) + double(pointerX_ - setupLastX_) / double(travel)));
                    setupLastX_ = pointerX_;
                    mixer_.setChannelShare(kScreenChannel + 1 + k, share);
                }
                if (shares && !pointerDown_ && track.contains(pointerX_, pointerY_)) {
                    share = hold(float(double(pointerX_ - track.left) / double(travel)));
                    mixer_.setChannelShare(kScreenChannel + 1 + k, share);
                }
                if (!pointerDown_) {
                    sliderHeld_ = -1;
                    const BootData::ScreenSound& trial = s.trial[size_t(k)];
                    // (Games 1 to 15: the trial sounds are already playing from the page's opening; letting go
                    // starts nothing.)
                    const bool playing = has(Feature::trialSoundsAtOpening);
                    try {
                        std::shared_ptr<const Sound> decoded;
                        if (!playing) decoded = resources_.sound(trial.name);
                        if (decoded) mixer_.play(kScreenChannel + 1 + k, decoded, 1, trial.volume);
                    } catch (const Error& ex) {
                        log("sound " + trial.name + " could not be decoded: " + ex.what());
                    }
                }
            }
            pointerOver_ = pointerOver_ || track.contains(pointerX_, pointerY_);
            const int32_t x = shares ? run.left + int32_t(double(travel) * double(share)) - s.knob.width() / 2
                                     : run.left + int32_t(now.volume[size_t(k)]) * travel / 100 - s.knob.width() / 2;
            if (screenPicture_) blit(screen_, x, run.middleY - s.knob.height() / 2, *screenPicture_, s.knob, screen_.bounds());
        }
        bool* const ticks2[] = {&now.closedCaptions, &now.autoMove};
        bool* const ticks3[] = {&now.closedCaptions, &now.playerSpeech, &now.characterSpeech};
        bool* const ticks4[] = {&now.closedCaptions, &now.interlacedVideo, &now.playerSpeech, &now.characterSpeech};
        bool* const* ticks = s.boxes == 4 ? ticks4 : s.boxes == 3 ? ticks3 : ticks2;
        // (Games 1 and 2: the boxes and Done take the pointer from 10 pixels
        // before their left and top edges to 15 past their right and bottom ones; a click on a box ticks or clears it
        // at once, and a click on any of them plays channel 24's sound and starts the press time, during which no other
        // click is taken.)
        // (Games 3 to 5: the same margins, press and wait, its press time the summary's frame
        // press time and its sound channel 23's begun again, Done acting once that channel has ended.)
        const bool wide = s.boxes == 3;
        const bool press3 = has(Feature::setupPressFrameTime);
        const uint32_t pressMs = press3 ? boot_.framePressMs : boot_.pressMs;
        const int pressChannel = press3 ? 23 : kPressChannel;
        const auto pressSound = [&] {
            if (press3) replayChannel(23);
            else playSlotSound(24);
        };
        const auto hits = [&](const Rect& r) {
            return wide ? Rect{r.left - 10, r.top - 10, r.right + 15, r.bottom + 15}.contains(pointerX_, pointerY_)
                        : r.contains(pointerX_, pointerY_);
        };
        for (int b = 0; b < int(s.boxes); ++b) {
            const Rect& box = s.box[size_t(b)];
            if (hits(box)) {
                pointerOver_ = true;
                if (released && sliderHeld_ == -1 && !(wide && buttonPress_.button >= 0)) {
                    *ticks[b] = !*ticks[b];
                    if (wide) {
                        buttonPress_ = ButtonPress{1 + b, Rect{}, box, pressMs, pressChannel};
                        pressSound();
                    }
                }
            }
            if (*ticks[b] && screenPicture_) {
                blit(screen_, box.left, box.top, *screenPicture_, s.tick, screen_.bounds());
            }
        }
        setSettings(now);
        // (Games 10 to 13: the brightness part, with the gamma in force; see tickGamma.)
        if (gammaInForce()) tickGamma(pressedNow, released, deltaMs);
        // (Game 15: the look button, as Done, opens the look page.)
        if (boot_.lookPage.read && !s.look.empty() && button(s.look, s.lookDown, s.lookLit)) {
            openLookPage();
        }
        if (has(Feature::setupDoneShowsPress) || wide) {
            // (Game V01: Done shows its pressed look, plays channel 24's sound and acts once
            // the summary's press time is over and that sound has ended, as its menu's buttons. Games 1 and 2 the
            // same, game 2's Done showing its lit look under the pointer.)
            if (buttonPress_.button >= 0) {
                const bool done = buttonPress_.button == 0;
                if (done && screenPicture_) blit(screen_, s.done.left, s.done.top, *screenPicture_, s.doneDown, screen_.bounds());
                if (buttonPressOver(deltaMs) && done) openScreen(Screen::Menu);
            } else if (hits(s.done)) {
                pointerOver_ = true;
                if (screenPicture_ && !s.doneLit.empty()) blit(screen_, s.done.left, s.done.top, *screenPicture_, s.doneLit, screen_.bounds());
                if (released && sliderHeld_ == -1) {
                    buttonPress_ = ButtonPress{0, s.doneDown, s.done, pressMs, pressChannel};
                    pressSound();
                }
            }
        } else if (button(s.done, s.doneDown, s.doneLit)) {
            openScreen(Screen::Menu);
        }
    } else if (screen_now_ == Screen::Credits) {
        // As in the original: the window starts empty, the names come up into it from the bottom a
        // step at a time, pass through, and leave by the top; then they start again.
        const BootData::CreditsScreen& c = boot_.credits;
        creditsMs_ += deltaMs;
        // (Game V01: at most one step a frame, once its time has come, the next a step's time
        // after it; the part of the picture shown copied keyed into its place; the left button found down goes back to
        // where the credits were opened from, the menu or the game.)
        if (has(Feature::creditsScroll) && !c.textImages.empty()) {
            if (creditsMs_ >= creditsPass_.nextMs) {
                stepCreditsPass();
                creditsPass_.nextMs = creditsMs_ + c.stepMs;
            }
            const CreditsPass& p = creditsPass_;
            if (creditsText_ && p.source.right >= p.source.left && p.source.bottom >= p.source.top) {
                blit(screen_, p.place.left, p.place.top, *creditsText_,
                     Rect{p.source.left, p.source.top, p.source.right + 1, p.source.bottom + 1}, screen_.bounds());
            }
            if (pointerDown_) {
                if (creditsCameFrom_ == Screen::Game) closeScreen();
                else openScreen(Screen::Menu);
            }
        } else {
            // The names' picture is used to its full height, as the original does: the height
            // the data gives is shorter.
            const int32_t namesHeight = creditsText_ ? creditsText_->height : c.textSource.height();
            const int32_t whole = namesHeight + c.window.height();
            int32_t moved = int32_t(creditsMs_ / c.stepMs) * int32_t(c.stepPixels);
            if (moved >= whole) {
                moved = 0;
                creditsMs_ = 0;
                if (!c.textImages.empty()) {
                    creditsPage_ = (creditsPage_ + 1) % c.textImages.size();
                    const std::string& next = c.textImages[creditsPage_];
                    creditsText_ = resources_.has(next) ? resources_.image(next) : nullptr;
                }
            }
            if (creditsText_) {
                const Rect names{c.textSource.left, 0, c.textSource.right, namesHeight};
                blit(screen_, c.window.left, c.window.bottom - moved, *creditsText_, names, c.window);
            }
            if (released) openScreen(Screen::Menu);  // any click goes back
        }
    } else if (screen_now_ == Screen::Help) {
        const BootData::HelpScreen& h = boot_.help;
        bool leave = false;
        if (has(Feature::helpDoneLitOnHover)) {
            // (Games 1 and 2, and game V01 as game 1: the
            // pointer over Done shows its lit look (game 2's; game 1 has none); a click shows its pressed look and
            // plays the sound on channel 24, and the page is left once the press time is over
            // and that sound has ended.)
            if (buttonPress_.button >= 0) {
                if (screenPicture_) blit(screen_, h.done.left, h.done.top, *screenPicture_, h.doneDown, screen_.bounds());
                leave = buttonPressOver(deltaMs);
            } else if (h.done.contains(pointerX_, pointerY_)) {
                pointerOver_ = true;
                if (screenPicture_ && !h.doneLit.empty()) blit(screen_, h.done.left, h.done.top, *screenPicture_, h.doneLit, screen_.bounds());
                if (released) {
                    buttonPress_ = ButtonPress{0, h.doneDown, h.done, boot_.pressMs, kPressChannel};
                    playSlotSound(24);
                }
            }
        } else if (has(Feature::screenButtonPress)) {
            // (Games 3 to 15: Done shows its pressed look, plays channel 23's
            // sound and the page is left once the summary's press time is over and that sound has ended.)
            if (buttonPress_.button >= 0) {
                if (screenPicture_) blit(screen_, h.done.left, h.done.top, *screenPicture_, h.doneDown, screen_.bounds());
                leave = buttonPressOver(deltaMs);
            } else if (button(h.done, h.doneDown, h.doneLit)) {
                buttonPress_ = ButtonPress{0, h.doneDown, h.done, boot_.pressMs, kPressChannel};
                playSlotSound(23);
            }
        } else {
            leave = button(h.done, h.doneDown, h.doneLit);
        }
        if (leave) {
            if (helpCameFrom_ == Screen::Menu) openScreen(Screen::Menu);
            else closeScreen();
        }
    } else {
        int clicked = -1;
        // (Game V01: every button takes a click; it shows its pressed look and plays the sound
        // on channel 24 (Continue with no game in play the one on channel 23), and acts once the summary's press time
        // is over and that sound has ended; Continue with no game in play, and Second Chance with no continue file,
        // then do nothing. No look is shown under the pointer. Game 1 the same, its menu chunk
        // having the same form; there Continue with no game in play and Second Chance with no continue file send the
        // menu back to its start: the pressed look goes, clicks are taken again, and the menu's music is started
        // again unless it is still playing.)
        if (boot_.menu.pressedOnly && !modern()) {
            if (buttonPress_.button >= 0) {
                if (screenPicture_) blit(screen_, buttonPress_.place.left, buttonPress_.place.top, *screenPicture_, buttonPress_.look, screen_.bounds());
                const int pressed = buttonPress_.button;
                if (buttonPressOver(deltaMs)) {
                    if (menuButtonWorks(size_t(pressed))) clicked = pressed;
                    else if (has(Feature::menuRefusalSound)) playScreenSound(boot_.menuSound);
                }
            } else {
                for (size_t b = 0; b < 8; ++b) {
                    const Rect& place = boot_.menu.place[b];
                    if (!place.contains(pointerX_, pointerY_)) continue;
                    pointerOver_ = true;
                    if (!released) break;
                    buttonPress_ = ButtonPress{int(b), boot_.menu.down[b], place, boot_.pressMs, kPressChannel};
                    playSlotSound(b == kMenuContinue && !gameUnderWay_ ? 23 : 24);
                    break;
                }
            }
        }
        // (In the modern presentation the platform's own menu is up in this one's place: see menuDo.)
        // (Games 3 to 15: a button let
        // go on shows its pressed look, plays channel 23's sound and acts once the summary's press time is over and
        // that sound has ended; meanwhile nothing else answers.)
        const bool pressShown = has(Feature::screenButtonPress) && !modern();
        const bool pressing = pressShown && buttonPress_.button >= 0;
        for (size_t b = 0; !modern() && !boot_.menu.pressedOnly && b < boot_.menu.place.size(); ++b) {
            const Rect& place = boot_.menu.place[b];
            if (!menuButtonWorks(b)) {
                if (screenPicture_) blit(screen_, place.left, place.top, *screenPicture_, boot_.menu.disabled[b], screen_.bounds());
            } else if (pressing) {
                if (buttonPress_.button == int(b) && screenPicture_) {
                    blit(screen_, place.left, place.top, *screenPicture_, boot_.menu.down[b], screen_.bounds());
                }
            } else if (button(place, boot_.menu.down[b], boot_.menu.lit[b])) {
                if (pressShown) {
                    buttonPress_ = ButtonPress{int(b), boot_.menu.down[b], place, boot_.pressMs, kPressChannel};
                    playSlotSound(23);
                } else {
                    clicked = int(b);
                }
            }
        }
        if (pressing) {
            const int pressed = buttonPress_.button;
            if (buttonPressOver(deltaMs)) clicked = pressed;
        }
        switch (clicked) {
            case kMenuContinue:
                closeScreen();
                break;
            case kMenuNewGame:
                // As the original: a game not saved is asked about once, and not again after a Cancel.
                if (unsaved_ && gameUnderWay_) {
                    unsaved_ = false;
                    askQuery(kAskNewGame);
                } else {
                    startNewGame();
                }
                break;
            case kMenuSecondChance: {
                const Bytes kept = secondChance_;
                closeScreen();
                restore(kept);
                gameUnderWay_ = true;
                log("second chance: taken");
                break;
            }
            case kMenuMore:
                openMorePages();
                break;
            case kMenuHelp:
                openScreen(Screen::Help);
                break;
            case kMenuCredits:
                openScreen(Screen::Credits);
                break;
            case kMenuSetup:
                openScreen(Screen::Setup);
                break;
            case kMenuLoadSave:
                openLoadSave();
                break;
            case kMenuExit:
                if (unsaved_ && gameUnderWay_) askQuery(kAskExit);
                else quitAsked_ = true;
                break;
            default:
                break;
        }
    }
    renderPointer();
}

// ── games 10 to 13: the brightness ─────────────────────────────────────────

// (Game 11, at its display's start: the lowest, highest and middle values are put back to 50, 150
// and 100 unless each lies on its side of the others, in that order, and the value is held between the lowest and the
// highest.)
void Engine::checkGammaRange() {
    int32_t& low = gammaRange_[0];
    int32_t& high = gammaRange_[1];
    int32_t& middle = gammaRange_[2];
    if (!(low < middle && low < high)) low = 50;
    if (middle <= low || middle >= high) middle = 100;
    if (high <= low || high <= middle) high = 150;
    settings_.gamma = uint32_t(std::clamp(int32_t(settings_.gamma), low, high));
}

// (Games 10 to 13: the ramp the screen takes is the screen's own ramp, read from the display as
// it opens, with each 16-bit entry times the value in hundredths, cut to a whole number, held at the most and at 0; at
// the middle value, the screen's own ramp copied; the screen's own ramp put back as the display closes. Games 10 and
// 11 take the hundredths as a single (the value over 100.0 stored as a single), their product exact; games 12 and 13
// the value times the double 0.01, and the entry times that, each rounded to a double. Krolmeister's platform choice,
// on every platform: it never reads or sets the system's display ramp; the screen's own ramp is taken as the straight
// one (level v as v times 257) and the ramp made from it is applied to the game's own picture, each 16-bit entry's
// upper byte the level shown.)
const Surface& Engine::gammaShown(const Surface& base) const {
    std::array<uint8_t, 256> ramp{};
    const double times = has(Feature::gammaShareDouble) ? double(settings_.gamma) * 0.01 : double(float(settings_.gamma) / 100.0f);
    for (uint32_t v = 0; v < 256; ++v) {
        const double product = double(v * 257u) * times;
        ramp[v] = uint8_t(std::min<uint32_t>(uint32_t(std::max(product, 0.0)), 65535u) >> 8);
    }
    gammaScreen_.width = base.width;
    gammaScreen_.height = base.height;
    gammaScreen_.pixels.resize(base.pixels.size());
    for (size_t i = 0; i < base.pixels.size(); ++i) {
        const uint32_t p = base.pixels[i];
        gammaScreen_.pixels[i] = (p & 0xFF000000u) | (uint32_t(ramp[(p >> 16) & 0xFF]) << 16) |
                                 (uint32_t(ramp[(p >> 8) & 0xFF]) << 8) | ramp[p & 0xFF];
    }
    return gammaScreen_;
}

// (Game 11, at the set-up page's opening: the slider's place from the value, 50 at the middle, the
// lowest at 0 and the highest at 100, each side by its own span, cut to a whole number.)
int32_t Engine::gammaPlaceOf(uint32_t gamma) const {
    const int32_t low = gammaRange_[0], high = gammaRange_[1], middle = gammaRange_[2];
    const int32_t g = int32_t(gamma);
    if (g == middle) return 50;
    if (g < middle) return int32_t(50.0f - 50.0f * float(middle - g) / float(std::max(middle - low, 1)));
    return int32_t(50.0f + 50.0f * float(g - middle) / float(std::max(high - middle, 1)));
}

void Engine::openGamma() {
    gammaButtonState_ = 0;
    gammaButtonLeftMs_ = 0;
    gammaHeld_ = false;
    gammaPlace_ = gammaPlaceOf(settings_.gamma);
}

// (Games 10 to 13: the set-up page's brightness part, its controls' classes as the
// original keeps them.) The label is a part of the page's picture. The button lights under the pointer; a click on it
// shows it pressed, plays its sound and sets the middle value at once, the pressed look staying for its press time
// and until its sound has ended. The slider's knob lights under the pointer (its rectangle taken from 5 past its left
// and top edges to 5 past its right and 10 past its bottom); held down there it is taken and follows the pointer
// across, kept on the track, while the pointer stays over it; its place (0 to 100, by its left along the track's
// length less its own width, cut to a whole number) sets the value as it changes: 50 the middle, below it toward the
// lowest and above it toward the highest by each side's span, cut to a whole number, the screen's ramp set at once.
void Engine::tickGamma(bool pressedNow, bool released, uint32_t deltaMs) {
    (void)pressedNow;
    const BootData::SetupScreen::Gamma& g = boot_.setup.gamma;
    if (screenPicture_) blit(screen_, g.labelPlace.left, g.labelPlace.top, *screenPicture_, g.labelSource, screen_.bounds());
    // The button.
    const bool overButton = g.buttonPlace.contains(pointerX_, pointerY_);
    if (overButton) pointerOver_ = true;
    if (gammaButtonState_ == 2) {
        gammaButtonLeftMs_ = gammaButtonLeftMs_ > deltaMs ? gammaButtonLeftMs_ - deltaMs : 0;
        if (gammaButtonLeftMs_ == 0 && !mixer_.playing(g.buttonSound.channel)) gammaButtonState_ = 0;
    } else {
        gammaButtonState_ = overButton ? 1 : 0;
        if (overButton && released) {
            gammaButtonState_ = 2;
            gammaButtonLeftMs_ = g.buttonPressMs;
            if (!g.buttonSound.name.empty()) playSound(g.buttonSound.name, g.buttonSound.channel, 1, g.buttonSound.volume);
            settings_.gamma = uint32_t(gammaRange_[2]);
            gammaPlace_ = 50;
            gammaHeld_ = false;
        }
    }
    try {
        if (resources_.has(g.buttonImage)) {
            const std::shared_ptr<const Surface> picture = resources_.image(g.buttonImage, false);
            blit(screen_, g.buttonPlace.left, g.buttonPlace.top, *picture, g.buttonLook[size_t(gammaButtonState_)], screen_.bounds());
        }
    } catch (const Error& ex) {
        log("the brightness button's picture could not be read: " + std::string(ex.what()));
    }
    // The slider.
    const Rect& track = g.trackPlace;
    const int32_t knobWidth = g.knobLook[0].width(), knobHeight = g.knobLook[0].height();
    const int32_t length = std::max(track.width() - knobWidth, 1);
    if (!gammaHeld_) gammaKnobLeft_ = track.left + int32_t(float(length) * (float(gammaPlace_) / 100.0f));
    const int32_t knobTop = track.top + track.height() / 2 - knobHeight / 2;
    const bool overKnob = pointerX_ >= gammaKnobLeft_ + 5 && pointerX_ <= gammaKnobLeft_ + knobWidth - 1 + 5 &&
                          pointerY_ >= knobTop + 5 && pointerY_ <= knobTop + knobHeight - 1 + 10;
    if (overKnob) pointerOver_ = true;
    if (!gammaHeld_ && overKnob && pointerDown_) {
        gammaHeld_ = true;
        gammaGrabX_ = pointerX_;
        gammaGrabLeft_ = gammaKnobLeft_;
    } else if (gammaHeld_ && overKnob && pointerDown_) {
        gammaKnobLeft_ = std::clamp(gammaGrabLeft_ + (pointerX_ - gammaGrabX_), track.left, track.left + length);
        const int32_t place = int32_t(float(gammaKnobLeft_ - track.left) / float(length) * 100.0f);
        if (place != gammaPlace_) {
            gammaPlace_ = place;
            const int32_t low = gammaRange_[0], high = gammaRange_[1], middle = gammaRange_[2];
            if (place == 50) {
                settings_.gamma = uint32_t(middle);
            } else {
                const float along = float(place - 50) / 50.0f;
                const float span = float(along < 0 ? middle - low : high - middle);
                settings_.gamma = uint32_t(std::max(0, int32_t(float(middle) + span * along)));
            }
        }
    } else if (gammaHeld_) {
        gammaHeld_ = false;
    }
    try {
        if (resources_.has(g.sliderImage)) {
            const std::shared_ptr<const Surface> plain = resources_.image(g.sliderImage, false);
            blit(screen_, track.left, track.top, *plain, g.trackSource, screen_.bounds());
            const std::shared_ptr<const Surface> knob = g.knobKeyed ? resources_.image(g.sliderImage, true) : plain;
            const size_t look = gammaHeld_ ? 2 : overKnob ? 1 : 0;
            blit(screen_, gammaKnobLeft_, knobTop, *knob, g.knobLook[look], screen_.bounds());
        }
    } catch (const Error& ex) {
        log("the brightness slider's picture could not be read: " + std::string(ex.what()));
    }
}

}  // namespace krol::game
