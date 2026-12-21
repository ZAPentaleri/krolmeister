// Part of the Krolmeister Project (2019-2026).

#include "phone.h"

#include <algorithm>

#include "engine.h"

namespace krol::game {

namespace {

// Where things are in the phone's chunk of the boot data (game 11's layout).
constexpr size_t kSourceAt = 39, kExtraImageAt = 311, kCloseLooksAt = 381, kZeroKeyAt = 991, kKeysAt = 1023, kKeySize = 65;
constexpr size_t kFontAt = 3384, kRingAt = 3388, kPickUpAt = 3421, kDialAgainAt = 3454, kLeastSize = 3487;
constexpr size_t kStarKey = 9, kZeroKey = 10, kHashKey = 11;
constexpr size_t kCall = 0, kWeb = 1, kDirectory = 2;
constexpr int kKeyChannel = 104;    // a channel of the engine's own, counted as effects
constexpr int kVoiceChannel = 102;  // and one counted as voice
constexpr uint32_t kBlinkMs = 400;
constexpr uint32_t kLongestStepMs = 20000;  // no step of a call waits on its sound for longer than this
constexpr size_t kLocalDigits = 7;
constexpr size_t kFirstContactsAt = 3487, kContactSize = 41;
constexpr size_t kFontTextAt = 2499;  // (game 10's form: see Phone::load)
constexpr size_t kBatteryFirstAt = 2339, kSignalWithAt = 2291, kLinesPlaceAt = 2014, kNoSignalLinesAt = 2054;
constexpr size_t kHelpKeyAt = 2210, kSmallScreenAt = 1998;
constexpr uint16_t kListedTag = 10, kUnlistedTag = 11;

std::string upper(std::string s) {
    for (char& c : s) c = char(c >= 'a' && c <= 'z' ? c - 32 : c);
    return s;
}

}  // namespace

// ── the keypad phone's layout ────────────────────────────────────────────

bool Phone::isKeypadForm(const Bytes& chunk, bool withoutFontText) {
    // (Games 10 and 11: the loader takes the fixed part, then as many 41-byte
    // entries as the count at its end gives; game 10's fixed part is 8 bytes shorter.)
    const size_t countAt = withoutFontText ? kFirstContactsAt - 8 : kFirstContactsAt;
    if (chunk.size() < countAt + 2) return false;
    const size_t count = size_t(chunk[countAt]) | size_t(chunk[countAt + 1]) << 8;
    return chunk.size() == countAt + 2 + count * kContactSize;
}

void Phone::load(const Bytes& chunk, const Rect& viewport, bool withoutFontText) {
    // (Game 10: its chunk lacks the two words at game 11's 2499th byte, where game 11 writes a
    // text in a font, which game 10 does not; every later field sits 8 bytes earlier.)
    const auto shifted = [withoutFontText](size_t offset) { return withoutFontText && offset >= kFontTextAt ? offset - 8 : offset; };
    if (chunk.size() < shifted(kLeastSize)) return;
    In in(chunk);
    image_ = in.name();
    in.seek(kSourceAt);
    source_ = in.rect();
    in.skip(16);
    place_ = in.rect().moved(viewport.left, viewport.top);
    in.seek(kExtraImageAt);
    extraImage_ = in.name();
    in.seek(kCloseLooksAt);
    for (Rect& look : closeLook_) look = in.rect();
    closePlace_ = in.rect();

    // The phone's buttons, one entry each: its lit picture, its place, and its sound. The first ten are
    // the digits zero to nine, then the star and the hash, then the buttons under the screen.
    auto key = [&](size_t entry) {
        in.seek(kZeroKeyAt + entry * kKeySize);
        Key k;
        k.lit = in.rect();
        k.place = in.rect();
        k.sound = in.name();
        return k;
    };
    for (size_t i = 0; i < kStarKey; ++i) keys_[i] = key(i + 1);  // 1 to 9
    keys_[kStarKey] = key(10);
    keys_[kZeroKey] = key(0);
    keys_[kHashKey] = key(11);
    for (size_t i = 0; i < buttons_.size(); ++i) buttons_[i] = key(12 + i);
    in.seek(kKeysAt + 14 * kKeySize + 33);
    callLit_ = in.rect();

    auto label = [&](size_t placeAt, size_t pictureAt) {
        Label l;
        in.seek(shifted(placeAt));
        l.place = in.rect();
        in.seek(shifted(pictureAt));
        l.picture = in.rect();
        return l;
    };
    welcome_ = label(2038, 2022);
    battery_ = label(2371, 2355);
    signal_ = label(2323, 2307);
    dialLabel_ = label(2130, 2114);
    webLabel_ = label(2162, 2146);
    directoryLabel_ = label(2194, 2178);
    typeMessage_ = label(2403, 2387);
    connected_ = label(2435, 2419);
    connecting_ = label(2483, 2451);
    directoryHeading_ = label(2619, 2603);
    // (Games 10 and 11: the battery's look is this one while the phone's first
    // setting is off, battery_'s picture while it is on.)
    in.seek(kBatteryFirstAt);
    batteryFirst_ = in.rect();
    // (Games 10 and 11: the signal's look with a signal, the place the no-signal
    // lines are written from, and the three lines.)
    in.seek(kSignalWithAt);
    signalWith_ = in.rect();
    in.seek(kLinesPlaceAt);
    linesX_ = in.s32() + 1;
    linesY_ = in.s16();
    in.seek(kNoSignalLinesAt);
    for (std::string& line : noSignalLines_) line = in.name(20);
    in.seek(2467);
    connectingOther_ = in.rect();
    in.seek(shifted(2571));
    arrow_ = in.rect();
    screenArea_ = welcome_.place;
    in.seek(shifted(kFontAt));
    font_ = in.u16();
    webFont_ = in.u16();
    in.seek(shifted(kRingAt));
    ringSound_ = in.name();
    in.seek(shifted(kPickUpAt));
    pickUpSound_ = in.name();
    in.seek(shifted(kDialAgainAt));
    dialAgainSound_ = in.name();
    // The table of numbers the phone starts with.
    in.seek(shifted(kFirstContactsAt));
    const uint16_t count = in.u16();
    for (uint16_t i = 0; i < count && in.remaining() >= kContactSize; ++i) {
        Contact c;
        c.tag = in.u16();
        for (uint8_t& d : c.digits) d = in.u8();
        c.name = in.name(20);
        c.scene = in.u16();
        c.sceneWord = in.u16();
        c.flag = in.s16();
        c.value = in.s16();
        if (!c.name.empty()) firstContacts_.push_back(c);
    }
    resetContacts();

    // The web side: the tall screen, the headings, and buttons with their two looks and place.
    in.seek(shifted(2539));
    bigSource_ = in.rect();
    bigArea_ = in.rect();
    auto two = [&](size_t at) {
        in.seek(shifted(at));
        Button b;
        b.rest = in.rect();
        b.lit = in.rect();
        b.place = in.rect();
        return b;
    };
    onlineHeading_ = label(2523, 2507);
    back_ = two(2635);
    mailButton_ = two(2779);
    browserButton_ = two(2827);
    scrollUp_ = two(2875);
    scrollDown_ = two(2923);
    searchButton_ = two(3019);
    bigBack_ = two(2971);
    bigHome_ = two(3067);
    searchHeading_ = label(3131, 3115);
    mailHeading_ = label(3195, 3179);
    browserHeading_ = label(3259, 3243);
    in.seek(shifted(3147));
    mailIcon_ = in.rect();
    mailOpenedIcon_ = in.rect();

    // (Games 10 and 11: the help key between the signal and the battery, its two
    // looks and place, and the key of its text; the help screen's heading; the small screen's back, up and down (the
    // web side's first three buttons); the help text's area, the small screen less what lies above the directory
    // heading's bottom and 2 rows more.)
    in.seek(kHelpKeyAt);
    helpButton_.rest = in.rect();
    helpButton_.lit = in.rect();
    helpButton_.place = in.rect();
    helpText_ = in.name();
    helpHeading_ = label(3227, 3211);
    listUp_ = two(2683);
    listDown_ = two(2731);
    in.seek(kSmallScreenAt);
    helpArea_ = in.rect();
    helpArea_.top = directoryHeading_.place.bottom + 2;
}

// ── the directory and the number typed ───────────────────────────────────

void Phone::resetContacts() {
    // The directory the game starts with, entry for entry (a number may be listed more than once, under other
    // flags: a dialed number reaches the one listed now, else the first that matches).
    contacts_ = firstContacts_;
    news_ &= uint8_t(~1u);  // the numbers the game starts with are not news
}

void Phone::takeStateFrom(const Phone& other) {
    contacts_ = other.contacts_;
    news_ = other.news_;
    batteryLow_ = other.batteryLow_;
    noSignal_ = other.noSignal_;
    pictures_ = other.pictures_;
    shownPicture_ = other.shownPicture_;
    links_ = other.links_;
    linkPage_ = other.linkPage_;
    linkFlag_ = other.linkFlag_;
    mail_ = other.mail_;
    lastWanted_ = other.lastWanted_;  // (games 10 and 11: kept for the game's run, not in saved games)
}

// As in the original: an entry whose first number is 10 is always listed, 11 never, and any other is the
// number of an event flag and is listed while that flag is set.
std::vector<size_t> Phone::listed(const Engine& e) const {
    std::vector<size_t> out;
    for (size_t i = 0; i < contacts_.size(); ++i) {
        const uint16_t tag = contacts_[i].tag;
        if (tag == kListedTag || (tag != kUnlistedTag && e.flag(int16_t(tag), 1))) out.push_back(i);
    }
    return out;
}

void Phone::addContact(const Contact& contact) {
    for (Contact& c : contacts_) {
        // (An entry of the same number but another flag is kept beside it: game 15 lists one
        // number under two flags, leading to two scenes.)
        if (c.digits == contact.digits && c.tag == contact.tag) {
            c = contact;
            return;
        }
    }
    contacts_.push_back(contact);
    news_ |= 1;
    // The original keeps the directory in order of name, capitals and small letters alike.
    std::stable_sort(contacts_.begin(), contacts_.end(), [](const Contact& a, const Contact& b) { return upper(a.name) < upper(b.name); });
}

std::string Phone::typed() const {
    std::string out;
    for (uint8_t d : typed_) out.push_back(char('0' + d));
    return out;
}

// How many digits make the number being typed complete: eleven if it starts with 1; otherwise
// seven, or fewer if what is typed so far is the start of a shorter number in the directory.
size_t Phone::digitsWanted() const {
    if (!typed_.empty() && typed_[0] == 1) return kDigits;
    for (const Contact& c : contacts_) {
        for (size_t i = 0; i < kLocalDigits && i < typed_.size(); ++i) {
            if (c.digits[i] != typed_[i]) break;
            if (i + 1 < kDigits && c.digits[i + 1] == kEndOfNumber) return i + 1;
        }
    }
    return kLocalDigits;
}

const Phone::Contact* Phone::dialed(const Engine& e) const {
    if (calling_ < contacts_.size()) return &contacts_[calling_];
    // (Games 10 and 11: a call put through with nothing typed looks for the first
    // entry of the whole table whose first digits, as many as the number last typed wanted, are all zeros; before any
    // number has been typed it finds none.)
    if (e.form<PhoneForm>(Layout::phoneForm) == PhoneForm::keypadPhoneWithSettings && typed_.empty()) {
        if (lastWanted_ == 0) return nullptr;
        for (const Contact& c : contacts_) {
            if (std::all_of(c.digits.begin(), c.digits.begin() + std::min(lastWanted_, kDigits), [](uint8_t d) { return d == 0; })) return &c;
        }
        return nullptr;
    }
    const auto matches = [&](const Contact& c) {
        size_t n = 0;
        while (n < kDigits && c.digits[n] != kEndOfNumber) ++n;
        return n == typed_.size() && std::equal(typed_.begin(), typed_.end(), c.digits.begin());
    };
    // (Of entries of one number, the one listed now is reached first: game 15 lists the brothers
    // under one flag, then, clearing it as it sets the next, under another that leads to another scene. An entry not
    // listed is still reached when none listed matches.)
    // (Game 15: a number dialed by hand reaches the first entry of the whole directory that
    // matches, listed or not; only a pick from the directory reaches the entry listed.)
    if (e.form<PhoneForm>(Layout::phoneForm) != PhoneForm::cameraPhoneSceneViewfinder) {
        for (size_t i : listed(e)) {
            if (matches(contacts_[i])) return &contacts_[i];
        }
    }
    for (const Contact& c : contacts_) {
        if (matches(c)) return &c;
    }
    return nullptr;
}

// ── opening, keys and calls ──────────────────────────────────────────────

void Phone::open(Engine& e) {
    if (!available() || !e.resources().has(image_)) {
        e.log("phone: the game has none this engine can show");
        return;
    }
    picture_ = e.resources().image(image_);
    extra_ = e.resources().has(extraImage_) ? e.resources().image(extraImage_) : nullptr;
    pagesPicture_ = !pagesImage_.empty() && e.resources().has(pagesImage_) ? e.resources().image(pagesImage_) : nullptr;
    cameraLook_ = cameraPhone_ && e.resources().has(cameraImage_) ? e.resources().image(cameraImage_) : nullptr;
    sending_ = false;
    e.behind_ = e.pointerShown_ && e.withoutPointer_.width == e.screen_.width ? e.withoutPointer_ : e.screen_;
    e.screen_now_ = Engine::Screen::Phone;
    mode_ = Mode::Home;
    callScene_ = 9999;
    calling_ = SIZE_MAX;
    callBack_ = false;
    typed_.clear();
    e.log("screen: phone (" + std::to_string(contacts_.size()) + " in the directory)");
}

void Phone::openWithCall(Engine& e, uint16_t scene) {
    open(e);
    if (e.screen_now_ != Engine::Screen::Phone) return;
    // No ringing tone here: in the original the phone comes up at the moment the call is picked up.
    callScene_ = scene;
    mode_ = Mode::Ringing;
    modeMs_ = 0;
    pickedUp_ = true;
    e.playSound(pickUpSound_, kKeyChannel, 1, 100);
    e.log("phone: a call is put through, to scene " + std::to_string(scene));
}

void Phone::press(Engine& e, size_t key) {
    e.playSound(keys_[key].sound, kKeyChannel, 1, 100);
    if (key == kStarKey || key == kHashKey) return;
    // (Game 13: a digit is ignored while the call is put through (the connecting screen);
    // on any other screen but home and dialing it starts a fresh number and goes to the dialing screen, stopping no
    // sound and no call.)
    // (Games 10 and 11: a digit is taken through every step of a call the player put
    // through, starting a fresh number on the dialing screen; the call is dropped, its sound cut by the key's own.)
    const PhoneForm form = e.form<PhoneForm>(Layout::phoneForm);
    if ((mode_ == Mode::Ringing || mode_ == Mode::NoAnswer) && form != PhoneForm::cameraPhoneAutoDial && form != PhoneForm::keypadPhoneWithSettings) return;
    if (mode_ == Mode::Ringing && (form != PhoneForm::keypadPhoneWithSettings || callScene_ != 9999)) return;
    pickedUp_ = false;
    if (mode_ != Mode::Dialing) typed_.clear();
    mode_ = Mode::Dialing;
    calling_ = SIZE_MAX;
    callBack_ = false;
    typed_.push_back(uint8_t(key == kZeroKey ? 0 : key + 1));
    lastWanted_ = digitsWanted();
    if (typed_.size() > kDigits) {
        typed_.clear();
        mode_ = Mode::Home;
    } else if ((!cameraPhone_ || e.form<PhoneForm>(Layout::phoneForm) == PhoneForm::cameraPhoneAutoDial) && typed_.size() >= digitsWanted()) {
        // (Game 13's later phone too: the call is placed by itself once enough digits are
        // in. The later phone of other games waits for its dial key.)
        placeCall(e);
    }
}

void Phone::dropCall() {
    pickedUp_ = false;
    calling_ = SIZE_MAX;
    answering_ = SIZE_MAX;
    callBack_ = false;
}

void Phone::placeCall(Engine& e) {
    mode_ = Mode::Ringing;
    modeMs_ = 0;
    pickedUp_ = false;
    e.playSound(ringSound_, kKeyChannel, 1, 100);
    e.log("phone: calling " + typed());
}

bool Phone::callStep(Engine& e) {
    // Each step lasts as long as its sound, as in the original: the ringing tone, then the
    // sound of the other end picking up, then the call. (A time limit guards against a
    // sound that never ends.)
    if (e.soundPlaying(kKeyChannel) && modeMs_ < kLongestStepMs) return false;
    const bool withSettings = e.form<PhoneForm>(Layout::phoneForm) == PhoneForm::keypadPhoneWithSettings;
    if (!pickedUp_) {
        // (Games 10 and 11: the number is looked up as the ring ends and emptied
        // then, found or not; the entry found answers. A directory pick is kept for a call put through again before
        // the dial-again voice.)
        if (withSettings && callScene_ == 9999) {
            const Contact* found = dialed(e);
            answering_ = found ? size_t(found - contacts_.data()) : SIZE_MAX;
            typed_.clear();
            if (!found) calling_ = SIZE_MAX;
        }
        if (callScene_ != 9999 || (withSettings ? answering_ < contacts_.size() : dialed(e) != nullptr)) {
            e.playSound(pickUpSound_, kKeyChannel, 1, 100);
            pickedUp_ = true;
            modeMs_ = 0;
            return false;
        }
    } else {
        // Answered: the phone goes away and the call's scene begins, to come back from after.
        const Contact* who = callScene_ != 9999 ? nullptr
                             : withSettings ? (answering_ < contacts_.size() ? &contacts_[answering_] : nullptr)
                                   : dialed(e);
        // (Games 10 and 11: an entry whose scene is 9999 answers without a scene; the phone goes home.)
        if (withSettings && who && who->scene == 9999) {
            dropCall();
            typed_.clear();
            mode_ = Mode::Home;
            return false;
        }
        e.log(who ? "phone: " + who->name + " answers" : "phone: the call connects");
        SceneChange to;
        to.scene = who ? who->scene : callScene_;
        // (Games 10 and 11: the entry's flag, if it has one, is set to the entry's value as the call
        // connects. The entry's word is passed with the change of scene as its continue-sound word: 0 stops the scene's
        // sounds before the next scene is loaded, anything else keeps them.)
        if (who && e.form<PhoneForm>(Layout::phoneForm) == PhoneForm::keypadPhoneWithSettings) {
            to.continueSound = who->sceneWord != 0;
            if (who->flag != kNoFlag) e.setFlag(Flag{who->flag, uint8_t(who->value)});
        }
        callScene_ = 9999;
        pickedUp_ = false;
        e.screen_now_ = Engine::Screen::Game;
        picture_.reset();
        extra_.reset();
        e.pushScene();
        e.phoneSceneUp_ = true;  // (the phone has put up its scene: see Engine::phoneSceneUp_)
        e.changeScene(to);
        return true;
    }
    // (Games 10 and 11: the dial-again voice goes through the one channel the
    // phone's keys, ring and pick-up share, so a key pressed over it cuts it short.)
    e.playSound(dialAgainSound_, withSettings ? kKeyChannel : kVoiceChannel, 1, 100);
    e.log("phone: no such number");
    mode_ = Mode::NoAnswer;
    modeMs_ = 0;
    return false;
}

void Phone::chooseListed(const std::vector<size_t>& shown, size_t at) {
    if (at >= shown.size()) return;
    chosen_ = shown[at];
    typeNumberOf(chosen_);
}

void Phone::typeNumberOf(size_t contact) {
    typed_.clear();
    for (uint8_t d : contacts_[contact].digits) {
        if (d == kEndOfNumber) break;
        typed_.push_back(d);
    }
}

// ── drawing, and each frame of the phone ─────────────────────────────────

void Phone::draw(Engine& e, const Label& label) const {
    if (extra_) blit(e.screen_, label.place.left, label.place.top, *extra_, label.picture, e.screen_.bounds());
}

// (Games 10 and 11: the battery is drawn on the home screen only, from one of two
// looks by the phone's first setting, which a game begins with off (game 10's record 129 sets it).)
void Phone::drawBattery(Engine& e) const {
    Label look = battery_;
    if (e.form<PhoneForm>(Layout::phoneForm) == PhoneForm::keypadPhoneWithSettings && e.keptTextOf("phone setting 10 a") != "1") look.picture = batteryFirst_;
    draw(e, look);
}

bool Phone::withoutSignal(const Engine& e) {
    return e.form<PhoneForm>(Layout::phoneForm) == PhoneForm::keypadPhoneWithSettings && e.keptTextOf("phone setting 10 b") == "1";
}

void Phone::tick(Engine& e, uint32_t deltaMs) {
    // Looking at a list ends its being new, as in the original.
    if (mode_ == Mode::Directory) news_ &= uint8_t(~1u);
    else if (mode_ == Mode::MailList) news_ &= uint8_t(~2u);
    else if (mode_ == Mode::Search) news_ &= uint8_t(~4u);
    const bool released = e.pointerWasDown_ && !e.pointerDown_;
    rightReleased_ = e.rightWasDown_ && !e.rightDown_;
    e.pointerWasDown_ = e.pointerDown_;
    e.rightWasDown_ = e.rightDown_;
    e.pointerKind_ = e.pointerArrow();
    e.pointerItem_ = -1;
    e.pointerOver_ = false;
    const int32_t px = e.pointerX_, py = e.pointerY_;

    e.screen_ = e.behind_;
    if (!picture_) return;
    // (The later phone is hidden while its camera is up, with no pointer but the viewfinder.)
    if (!cameraPhone_ || mode_ != Mode::Camera) blit(e.screen_, place_.left, place_.top, *picture_, big() ? bigSource_ : source_, e.screen_.bounds());
    if (cameraPhone_) {
        tickCameraPhone(e, deltaMs, released);
        // (Game 13: while the viewfinder is up the pointer is shape 24, unlit.)
        if (e.screen_now_ == Engine::Screen::Phone && mode_ == Mode::Camera && e.form<PhoneForm>(Layout::phoneForm) == PhoneForm::cameraPhoneAutoDial) {
            e.pointerKind_ = 24;
            e.pointerOver_ = false;
            e.renderPointer();
            return;
        }
        // (Game 15: while the phone's camera is up the scene's hover, which runs only over the
        // view, sets the empty shape 23, unlit, and puts the viewfinder's box there; off the view the arrow stays.)
        int32_t vx = 0, vy = 0;
        if (e.screen_now_ == Engine::Screen::Phone && mode_ == Mode::Camera && e.form<PhoneForm>(Layout::phoneForm) == PhoneForm::cameraPhoneSceneViewfinder && e.pointerInViewport(vx, vy)) {
            e.pointerKind_ = 23;
            e.pointerOver_ = false;
            e.renderPointer();
            return;
        }
        if (e.screen_now_ != Engine::Screen::Phone || mode_ == Mode::Camera) return;
    } else if (mode_ >= Mode::Online && !(e.form<PhoneForm>(Layout::phoneForm) == PhoneForm::keypadPhoneWithSettings && (mode_ == Mode::Online || mode_ == Mode::Help))) {
        if (!big() && e.form<PhoneForm>(Layout::phoneForm) != PhoneForm::keypadPhoneWithSettings) {
            drawBattery(e);
            draw(e, signal_);
        }
        onlineMs_ += deltaMs;
        tickOnline(e, released);
    } else {
    // The screen, by what the phone is doing.
    // (Games 10 and 11: the battery and the signal are drawn on the home screen
    // only, the phone's other screens showing its own picture there. The online menu (its state 11) keeps the keypad
    // side at work, as home does: a digit starts a fresh number, the call key goes home, the web and directory keys
    // as on home. Without a signal (the phone's second setting) the keypad side is dead but for the web key on home,
    // and dead wholly on the online menu.)
    const bool withSettings = e.form<PhoneForm>(Layout::phoneForm) == PhoneForm::keypadPhoneWithSettings;
    const bool signalOff = withSettings && withoutSignal(e);
    const Fonts& fonts = e.fonts();
    const size_t font = std::min<size_t>(font_, fonts.count() ? fonts.count() - 1 : 0);
    const int32_t lineHeight = fonts.count() ? fonts.lineHeight(font) : 12;
    if (!withSettings) {
        drawBattery(e);
        draw(e, signal_);
    }
    modeMs_ += deltaMs;
    switch (mode_) {
        case Mode::Home:
            if (withSettings) {
                // (The battery, the signal's look by the second setting, the web and directory labels; then,
                // without a signal and with a first line, the three no-signal lines, their pens 10 rows above the
                // place's row, 20 and 50 below it; else the welcome picture. No dial label while nothing is typed.)
                drawBattery(e);
                Label signal = signal_;
                if (!signalOff) signal.picture = signalWith_;
                draw(e, signal);
                draw(e, webLabel_);
                draw(e, directoryLabel_);
                if (signalOff && !noSignalLines_.front().empty()) {
                    const int32_t pens[3] = {linesY_ - 10, linesY_ + 20, linesY_ + 50};
                    for (size_t i = 0; i < noSignalLines_.size(); ++i) {
                        fonts.draw(e.screen_, font, linesX_, pens[i], noSignalLines_[i], e.screen_.bounds(), true);
                    }
                } else {
                    draw(e, welcome_);
                }
                // (The help key is at work on the home screen only, with a signal; it has no sound of its own.)
                if (!signalOff && button(e, helpButton_, released)) openHelp(e);
                break;
            }
            draw(e, welcome_);
            draw(e, dialLabel_);
            draw(e, webLabel_);
            draw(e, directoryLabel_);
            break;
        case Mode::Online:  // (games 10 and 11 only: the online menu on the small screen, the keypad side below it)
            onlineMs_ += deltaMs;
            tickOnline(e, released);
            break;
        case Mode::Help: {
            // (Games 10 and 11 only: the heading, then the text through its area;
            // back goes home; up and down move the text by a line and a quarter of the web side's face, up only to the
            // top once less than two such steps are left above, down no further than the text's end. The keypad side
            // stays at work as on home.)
            draw(e, helpHeading_);
            if (pageText_) blit(e.screen_, helpArea_.left, helpArea_.top - pageScroll_, *pageText_, pageText_->bounds(), helpArea_);
            const size_t pageFont = std::min<size_t>(webFont_, fonts.count() ? fonts.count() - 1 : 0);
            const int32_t pageLine = fonts.count() ? fonts.lineHeight(pageFont) : 12;
            const int32_t step = pageLine + pageLine / 4;
            if (button(e, listUp_, released)) pageScroll_ = pageScroll_ < 2 * step ? 0 : pageScroll_ - step;
            if (button(e, listDown_, released) && pageHeight_ > helpArea_.height()) {
                pageScroll_ = std::min(pageScroll_ + helpArea_.height() + step, pageHeight_) - helpArea_.height();
            }
            if (button(e, back_, released)) {
                typed_.clear();
                mode_ = Mode::Home;
            }
            break;
        }
        case Mode::Dialing:
            draw(e, typeMessage_);
            draw(e, dialLabel_);
            break;
        case Mode::Ringing: {
            draw(e, connected_);
            Label frame = connecting_;
            if ((modeMs_ / kBlinkMs) % 2) frame.picture = connectingOther_;
            draw(e, frame);
            // (Games 10 and 11: back, shown through a call put through from the directory or help, ends it and goes
            // home, the call's sound playing out.)
            if (withSettings && callBack_ && button(e, back_, released)) {
                dropCall();
                typed_.clear();
                mode_ = Mode::Home;
                break;
            }
            if (callStep(e)) return;
            break;
        }
        case Mode::NoAnswer:
            draw(e, typeMessage_);
            if (withSettings && callBack_ && button(e, back_, released)) {
                dropCall();
                typed_.clear();
                mode_ = Mode::Home;
                break;
            }
            if (!e.soundPlaying(withSettings ? kKeyChannel : kVoiceChannel) || modeMs_ >= kLongestStepMs) {
                typed_.clear();
                mode_ = Mode::Home;
            }
            break;
        case Mode::Directory: {
            draw(e, directoryHeading_);
            int32_t y = screenArea_.top + lineHeight + 6;
            const std::vector<size_t> shown = listed(e);
            if (e.form<PhoneForm>(Layout::phoneForm) == PhoneForm::keypadPhoneWithSettings) {
                // (Game 11: opening the directory chooses its first entry, at the top, and every
                // choice puts the entry's number where typing puts digits; the two arrows move the list a row at
                // a time, the lit row staying on its entry while it can.)
                const size_t fit = size_t(std::max<int32_t>((screenArea_.bottom - y) / std::max(lineHeight + 2, 1), 1));
                if (chosen_ >= contacts_.size() && !shown.empty()) {
                    listScroll_ = 0;
                    listRow_ = 0;
                    chooseListed(shown, 0);
                }
                // (Games 10 and 11: the arrows are the small screen's up and down, shown while
                // the directory is, as is its back key, which goes home.)
                if (button(e, back_, released)) {
                    typed_.clear();
                    mode_ = Mode::Home;
                    break;
                }
                const bool down = button(e, listDown_, released), up = button(e, listUp_, released);
                if (listScroll_ + fit < shown.size() && down) {
                    ++listScroll_;
                    if (listRow_ > 0) --listRow_;
                    else chooseListed(shown, listScroll_ + listRow_);
                }
                if (listScroll_ > 0 && up) {
                    --listScroll_;
                    if (listRow_ + 1 < fit && listScroll_ + listRow_ + 1 < shown.size()) ++listRow_;
                    else chooseListed(shown, listScroll_ + listRow_);
                }
                for (size_t row = 0; row < fit && listScroll_ + row < shown.size(); ++row) {
                    const size_t i = shown[listScroll_ + row];
                    const Rect place{screenArea_.left, y, screenArea_.right, y + lineHeight + 2};
                    if (place.contains(px, py)) {
                        e.pointerOver_ = true;
                        if (released) {
                            listRow_ = row;
                            chooseListed(shown, listScroll_ + row);
                        }
                    }
                    if (row == listRow_ && extra_) blit(e.screen_, screenArea_.left + 4, y + 2, *extra_, arrow_, e.screen_.bounds());
                    fonts.draw(e.screen_, font, screenArea_.left + 16, y, contacts_[i].name, screenArea_);
                    y += lineHeight + 2;
                }
                break;
            }
            if (chosen_ >= contacts_.size() && !shown.empty()) chosen_ = shown.front();
            for (size_t i : shown) {
                if (y + lineHeight > screenArea_.bottom) break;
                const Rect row{screenArea_.left, y, screenArea_.right, y + lineHeight + 2};
                if (row.contains(px, py)) {
                    e.pointerOver_ = true;
                    if (released) chosen_ = i;
                }
                if (i == chosen_ && extra_) blit(e.screen_, screenArea_.left + 4, y + 2, *extra_, arrow_, e.screen_.bounds());
                fonts.draw(e.screen_, font, screenArea_.left + 16, y, contacts_[i].name, screenArea_);
                y += lineHeight + 2;
            }
            break;
        }
        default:
            break;
    }
    if (mode_ == Mode::Dialing || mode_ == Mode::Ringing || mode_ == Mode::NoAnswer) {
        fonts.draw(e.screen_, font, screenArea_.left + 8, screenArea_.top + lineHeight + 8, typed(), screenArea_);
    }

    // Keys and buttons: lit under the pointer, and acted on when the press ends over them.
    auto over = [&](const Rect& place, const Rect& lit) {
        if (!place.contains(px, py)) return false;
        e.pointerOver_ = true;
        if (extra_) blit(e.screen_, place.left, place.top, *extra_, lit, e.screen_.bounds());
        return released;
    };
    // (Games 10 and 11: the keypad side's keys at work, the web key apart; none on the tall screens.)
    const bool keysOn = !big() && !signalOff;
    const bool playerCalling = withSettings && callScene_ == 9999;  // (a call the player put through, not one the game did)
    const bool webOn = !big() && (!signalOff || mode_ == Mode::Home);
    for (size_t k = 0; keysOn && k < keys_.size(); ++k) {
        if (over(keys_[k].place, keys_[k].lit)) press(e, k);
    }
    const bool canCall = (mode_ == Mode::Dialing && !typed_.empty()) || (mode_ == Mode::Directory && chosen_ < contacts_.size());
    if (canCall && keysOn && extra_) blit(e.screen_, buttons_[kCall].place.left, buttons_[kCall].place.top, *extra_, callLit_, e.screen_.bounds());
    const bool callPressed = keysOn && over(buttons_[kCall].place, buttons_[kCall].lit);
    if (callPressed && withSettings && mode_ == Mode::Online) {
        e.playSound(buttons_[kCall].sound, kKeyChannel, 1, 100);
        typed_.clear();
        mode_ = Mode::Home;
    } else if (callPressed && (canCall || (withSettings && (((mode_ == Mode::Home || mode_ == Mode::Help) && typed_.empty()) ||
                                                    (playerCalling && (mode_ == Mode::Ringing || mode_ == Mode::NoAnswer)))))) {
        // (Games 10 and 11: on home and help the call key with nothing typed puts a
        // call through too, the number being all zeros (see Phone::dialed); through a call it puts the call through
        // afresh, with the number or directory pick it still has. Back, which the directory and help show, stays
        // shown and at work while the call is put through. A directory pick calls that entry.)
        e.playSound(buttons_[kCall].sound, kKeyChannel, 1, 100);
        if (mode_ != Mode::Ringing && mode_ != Mode::NoAnswer) callBack_ = withSettings && (mode_ == Mode::Directory || mode_ == Mode::Help);
        if (mode_ == Mode::Directory) {
            typeNumberOf(chosen_);
            if (withSettings) calling_ = chosen_;
        }
        placeCall(e);
    }
    // (Games 10 and 11: the directory and web keys are at work through a call the player put through, dropping it;
    // the directory key opens the directory afresh from the directory too.)
    const bool callBusy = mode_ == Mode::Ringing && !playerCalling;
    if (keysOn && over(buttons_[kDirectory].place, buttons_[kDirectory].lit) && !callBusy) {
        e.playSound(buttons_[kDirectory].sound, kKeyChannel, 1, 100);
        mode_ = mode_ == Mode::Directory && !withSettings ? Mode::Home : Mode::Directory;
        chosen_ = contacts_.size();  // the first listed, once drawn
        typed_.clear();
        if (withSettings) {
            listScroll_ = 0;
            listRow_ = 0;
            dropCall();
        }
    }
    if (webOn && over(buttons_[kWeb].place, buttons_[kWeb].lit) && !callBusy) {
        e.playSound(buttons_[kWeb].sound, kKeyChannel, 1, 100);
        typed_.clear();
        mode_ = Mode::Online;
        if (withSettings) dropCall();
    }
    }  // the keypad's side of the phone
    // (Games 10 and 11: the close button is neither drawn nor at work on the tall
    // screens, and is at work through any call, a call the game put through too, which closing the phone drops.)
    const bool closeDuringCalls = e.form<PhoneForm>(Layout::phoneForm) == PhoneForm::keypadPhoneWithSettings && !cameraPhone_;
    const bool closeOn = !(closeDuringCalls && big());
    if (closeOn && closePlace_.contains(px, py)) {
        e.pointerOver_ = true;
        blit(e.screen_, closePlace_.left, closePlace_.top, *picture_, closeLook_[e.pointerDown_ ? 2 : 1], e.screen_.bounds());
        if (released && (mode_ != Mode::Ringing || closeDuringCalls)) {
            close(e);
            return;
        }
    }
    e.renderPointer();
}

// The phone put away, as its close button puts it away (games 10 and 11: the call being put through dropped).
void Phone::close(Engine& e) {
    if (e.form<PhoneForm>(Layout::phoneForm) == PhoneForm::keypadPhoneWithSettings && !cameraPhone_) {
        callScene_ = 9999;
        dropCall();
    }
    e.screen_now_ = Engine::Screen::Game;
    picture_.reset();
    extra_.reset();
    e.log("screen: game");
}


// ── the web side ────────────────────────────────────────────────────────

namespace {

constexpr size_t kPagesImageAt = 0, kPageSize = 215, kFirstPageAt = 33, kMostPages = 19;
constexpr int32_t kPageMargin = 6, kListLine = 4;
constexpr uint32_t kOpeningMs = 700;  // how long a message's opened envelope shows before the message does

}  // namespace

// The pages: the picture they share, then for each its text's key and its pictures. (Games 10 to 13, games
// 10, 11 and 13: a count, then ten entries of a word, the line the picture goes before, and its place in
// the pages' picture; the writer takes ten at most.)
void Phone::loadPages(const Bytes& chunk) {
    if (chunk.size() < kFirstPageAt + kPageSize) return;
    In in(chunk);
    in.seek(kPagesImageAt);
    pagesImage_ = in.name();
    for (size_t i = 0; i < kMostPages && kFirstPageAt + (i + 1) * kPageSize <= chunk.size(); ++i) {
        in.seek(kFirstPageAt + i * kPageSize);
        WebPage page;
        page.key = in.name();
        const int16_t count = in.s16();
        for (int16_t n = 0; n < std::min<int16_t>(count, 10); ++n) {
            const int32_t line = in.s16();
            page.pictures.emplace_back(line, in.rect());
        }
        if (!page.pictures.empty()) page.picture = page.pictures.front().second;
        if (!page.key.empty()) pages_.push_back(page);
    }
}

// As in the original: a link already there has its page and flag written afresh; a new one goes last.
void Phone::addLink(const std::string& key, int32_t page, int16_t flag) {
    linkPage_.resize(links_.size(), -1);
    linkFlag_.resize(links_.size(), -1);
    auto found = std::find(links_.begin(), links_.end(), key);
    if (found == links_.end()) {
        links_.push_back(key);
        linkPage_.push_back(page);
        linkFlag_.push_back(flag);
    } else {
        linkPage_[size_t(found - links_.begin())] = page;
        linkFlag_[size_t(found - links_.begin())] = flag;
    }
    news_ |= 4;
}

// As in the original, the newest message is first in the list.
// (Games 10 and 11: a message whose heading is already listed keeps its place, its words and
// flag written afresh and its opened mark cleared, and the phone's icon is lit as for a new one.)
void Phone::addMail(const std::string& heading, const std::string& body, int16_t flag, bool rewrite) {
    for (Mail& m : mail_) {
        if (m.heading != heading) continue;
        if (rewrite) {
            m.body = body;
            m.flag = flag;
            m.opened = false;
            news_ |= 2;
        }
        return;
    }
    mail_.insert(mail_.begin(), Mail{heading, body, flag});
    news_ |= 2;
}

bool Phone::button(Engine& e, const Button& b, bool released) const {
    const bool over = b.place.contains(e.pointerX_, e.pointerY_);
    if (extra_) blit(e.screen_, b.place.left, b.place.top, *extra_, over ? b.lit : b.rest, e.screen_.bounds());
    if (over) e.pointerOver_ = true;
    return over && released;
}

// Sets a page out: its picture, if it has one, then its text.
void Phone::showPage(Engine& e, const std::string& textKey, const Rect& picture) {
    const Fonts& fonts = e.fonts();
    const size_t font = std::min<size_t>(webFont_, fonts.count() ? fonts.count() - 1 : 0);
    int32_t used = 0;
    pageText_ = std::make_shared<const Surface>(
        fonts.render(font, e.text(textKey), bigArea_.width() - 2 * kPageMargin, 1, 0, 0, used));
    pagePicture_ = picture;
    pageHeight_ = (picture.empty() ? 0 : picture.height() + kPageMargin) + used + kPageMargin;
    pageScroll_ = 0;
    pageWritten_ = false;
}

// (Games 10 to 13) A web page as the game's text writer lays it
// out from the screen's corner: the text from the width of the face's "o" in from the left, the first line's letters
// standing on the row twice that far down, each further line a line lower. Before each line (counted from 0, as
// wrapped) come the pictures whose word names it, in their order: each that width in from the left and that far below
// the row the line was to stand on, the line then standing twice that far below the picture's bottom; for the first
// line the row is first put back to the top for each picture, the line then standing three times that far below the
// top plus the picture's height. A picture naming no line of the text is not drawn.
void Phone::showPage(Engine& e, const WebPage& page) {
    const Fonts& fonts = e.fonts();
    const size_t font = std::min<size_t>(webFont_, fonts.count() ? fonts.count() - 1 : 0);
    const int32_t o = fonts.count() ? std::max(fonts.width(font, "o"), 1) : 6;
    const int32_t rise = fonts.count() ? fonts.letterHeight(font) : 10;
    const std::vector<std::string> lines = fonts.count() ? fonts.wrap(font, e.text(page.key), std::max(bigArea_.width() - o, 16)) : std::vector<std::string>{};
    struct Placed { Rect source; int32_t x, y; };
    std::vector<Placed> placed;
    std::vector<int32_t> rows;
    int32_t row = 2 * o, bottom = 0;
    for (size_t i = 0; i < lines.size(); ++i) {
        for (const auto& [line, source] : page.pictures) {
            if (line != int32_t(i) || source.empty()) continue;
            if (i == 0) row = 0;
            placed.push_back({source, o, row + o});
            bottom = std::max(bottom, row + o + source.height());
            row += (i == 0 ? 3 * o : 2 * o) + source.height();
        }
        rows.push_back(row);
        row += fonts.lineHeight(font, lines[i]);
    }
    const int32_t used = row - rise;
    Surface out(std::max(bigArea_.width(), 1), std::max({used + (fonts.count() ? fonts.lineHeight(font) : 12), bottom, 1}), 0);
    if (pagesPicture_) {
        for (const Placed& p : placed) blit(out, p.x, p.y, *pagesPicture_, p.source, out.bounds());
    }
    for (size_t i = 0; i < lines.size(); ++i) fonts.draw(out, font, o, rows[i] - rise, lines[i], out.bounds());
    pageText_ = std::make_shared<const Surface>(std::move(out));
    pagePicture_ = Rect{};
    pageHeight_ = std::max(used, bottom);
    pageScroll_ = 0;
    pageWritten_ = true;
}

// (Games 13 to 15: the help page, the web page and the e-mail message are written by the
// game's text writer on a surface filled with their color, and the surface is put in its area, edges in, whole: the
// area shows that color behind the text. Games 14 and 15 put them in the same way.)
void Phone::fillTextArea(Engine& e, const Rect& area, size_t which) const {
    if (!textColorsRead_ || which >= textColors_.size() || area.empty()) return;
    fill(e.screen_, {area.left, area.top, area.right + 1, area.bottom + 1}, textColors_[which]);
}

void Phone::openHelp(Engine& e) {
    // The text's face is the phone's second, the web side's. (Games 10 and 11: the
    // phone's text writer keeps the width of the face's "o" from the left edge, its first line's letters standing on
    // the row twice that far down, as the notebook's text does. Game 13 lays its help out from the area's corner.)
    const Fonts& fonts = e.fonts();
    const size_t font = std::min<size_t>(webFont_, fonts.count() ? fonts.count() - 1 : 0);
    int32_t left = 0, top = 0;
    if (e.form<PhoneForm>(Layout::phoneForm) == PhoneForm::keypadPhoneWithSettings && fonts.count()) {
        left = std::max(fonts.width(font, "o"), 1);
        top = std::max(2 * left - fonts.letterHeight(font), 0);
    }
    int32_t used = 0;
    pageText_ = std::make_shared<const Surface>(fonts.render(font, e.text(helpText_), helpArea_.width(), 1, left, top, used));
    pagePicture_ = Rect{};
    pageHeight_ = used;
    pageScroll_ = 0;
    pageWritten_ = false;
    typed_.clear();
    mode_ = Mode::Help;
}

// The online menu on the phone's small screen, and the pages on its tall one.
void Phone::tickOnline(Engine& e, bool released) {
    const Fonts& fonts = e.fonts();
    const size_t font = std::min<size_t>(webFont_, fonts.count() ? fonts.count() - 1 : 0);
    const int32_t lineHeight = fonts.count() ? fonts.lineHeight(font) : 12;
    if (mode_ == Mode::Online) {
        draw(e, onlineHeading_);
        if (button(e, mailButton_, released)) mode_ = Mode::MailList;
        // (Games 10 and 11: without a signal the browser's button is neither drawn
        // nor at work; back and the e-mail are.)
        if (!(e.form<PhoneForm>(Layout::phoneForm) == PhoneForm::keypadPhoneWithSettings && withoutSignal(e)) && button(e, browserButton_, released)) {
            mode_ = Mode::Browser;
            if (!pages_.empty()) showPage(e, pages_.front());
        }
        if (button(e, back_, released)) mode_ = Mode::Home;
        return;
    }

    // (Game 13: buttons 16 to 26 are the big screen's, each screen showing its own; back (16,
    // 24) goes home from every screen but the e-mail message, which goes back to the list; up and down (22, 23) move
    // the page on the browser and the message, and the list's top on the e-mail list and the search list. The page's
    // step is the earlier phone's.)
    const bool autoDialPhone = cameraPhone_ && e.form<PhoneForm>(Layout::phoneForm) == PhoneForm::cameraPhoneAutoDial;
    auto goHome = [&]() {
        typed_.clear();
        sending_ = false;
        mode_ = Mode::Home;
    };
    // The list's top moved by up and down, within the count of its lines.
    auto listButtons = [&](size_t count) {
        if (!autoDialPhone) return;
        if (button(e, scrollUp_, released) && bigListTop_ > 0) --bigListTop_;
        if (button(e, scrollDown_, released) && bigListTop_ + 1 < count) ++bigListTop_;
        if (bigListTop_ >= count) bigListTop_ = count > 0 ? count - 1 : 0;
    };
    // A list of lines to pick from: returns the one clicked, or -1.
    auto list = [&](const std::vector<std::string>& lines, bool withIcon) {
        int picked = -1;
        int32_t y = bigArea_.top + kPageMargin;
        for (size_t i = autoDialPhone ? bigListTop_ : 0; i < lines.size() && y + lineHeight <= bigArea_.bottom; ++i) {
            const Rect row{bigArea_.left, y, bigArea_.right, y + lineHeight + kListLine};
            const int32_t indent = withIcon ? mailIcon_.width() + kPageMargin : 0;
            if (withIcon && extra_) {
                blit(e.screen_, bigArea_.left + kPageMargin, y, *extra_, int(i) == opening_ ? mailOpenedIcon_ : mailIcon_, bigArea_);
            }
            // Only a line's first row is shown in a list.
            const std::vector<std::string> rows = fonts.wrap(font, lines[i], bigArea_.width() - indent - 2 * kPageMargin);
            if (!rows.empty()) fonts.draw(e.screen_, font, bigArea_.left + kPageMargin + indent, y, rows.front(), bigArea_);
            if (row.contains(e.pointerX_, e.pointerY_)) {
                e.pointerOver_ = true;
                if (released) picked = int(i);
            }
            y += std::max(lineHeight, withIcon ? mailIcon_.height() : 0) + kListLine;
        }
        return picked;
    };

    switch (mode_) {
        case Mode::Browser:
        case Mode::Page:
        case Mode::Message: {
            // The browser's first page has the search button where the others have their heading.
            if (mode_ != Mode::Browser) draw(e, mode_ == Mode::Message ? mailHeading_ : browserHeading_);
            // The page, through the screen's area; the two arrows move it when it is longer than the screen.
            int32_t y = bigArea_.top + (pageWritten_ ? 0 : kPageMargin) - pageScroll_;
            fillTextArea(e, bigArea_, mode_ == Mode::Message ? 2 : 1);
            if (pageWritten_ && pageText_) {
                blit(e.screen_, bigArea_.left, y, *pageText_, pageText_->bounds(), bigArea_);
            } else if (!pagePicture_.empty() && pagesPicture_) {
                blit(e.screen_, bigArea_.left + (bigArea_.width() - pagePicture_.width()) / 2, y, *pagesPicture_, pagePicture_, bigArea_);
                y += pagePicture_.height() + kPageMargin;
            }
            if (pageText_ && !pageWritten_) blit(e.screen_, bigArea_.left + kPageMargin, y, *pageText_, pageText_->bounds(), bigArea_);
            const int32_t most = std::max(pageHeight_ - bigArea_.height(), 0);
            if (most > 0 || autoDialPhone) {
                // As the original moves a page: a line and a quarter of text, and a tenth of the
                // page's length besides (but not more than the screen's height less 30).
                const int32_t step = lineHeight + lineHeight / 4 + std::min(pageHeight_ / 10, bigArea_.height() - 30);
                const bool up = (pageScroll_ > 0 || autoDialPhone) && button(e, scrollUp_, released);
                const bool down = (pageScroll_ < most || autoDialPhone) && button(e, scrollDown_, released);
                if (up) pageScroll_ = std::max(pageScroll_ - step, 0);
                if (down) pageScroll_ = std::min(pageScroll_ + step, most);
            }
            if (mode_ == Mode::Browser) {
                if (button(e, searchButton_, released)) {
                    mode_ = Mode::Search;
                    bigListTop_ = 0;
                }
                if (button(e, bigBack_, released)) {
                    if (autoDialPhone) goHome();
                    else mode_ = Mode::Online;
                }
            } else if (button(e, bigBack_, released)) {
                if (autoDialPhone && mode_ != Mode::Message) goHome();
                else mode_ = pageCameFrom_;
            }
            break;
        }
        case Mode::Search: {
            draw(e, searchHeading_);
            std::vector<std::string> titles;
            for (const std::string& key : links_) titles.push_back(e.text(key));
            listButtons(titles.size());
            const int picked = list(titles, false);
            if (picked >= 0 && size_t(picked) < linkFlag_.size() && linkFlag_[size_t(picked)] != -1) {
                e.setFlag(linkFlag_[size_t(picked)], 1);  // as the original does when a link is opened
            }
            const int32_t numbered = picked >= 0 && size_t(picked) < linkPage_.size() ? linkPage_[size_t(picked)] : -1;
            if (numbered > 0 && size_t(numbered) < pages_.size()) {
                // The link's record gives the number of its page in the table of pages.
                showPage(e, pages_[size_t(numbered)]);
                pageCameFrom_ = Mode::Search;
                mode_ = Mode::Page;
            } else if (picked >= 0) {
                // A link from a save that does not keep its page's number: the page whose key has
                // the link's digits (the same page for every link in game 11).
                std::string digits;
                for (char c : links_[size_t(picked)]) {
                    if (c >= '0' && c <= '9') digits.push_back(c);
                }
                for (const WebPage& page : pages_) {
                    if (&page == &pages_.front()) continue;
                    std::string theirs;
                    for (char c : page.key) {
                        if (c >= '0' && c <= '9') theirs.push_back(c);
                    }
                    if (theirs != digits) continue;
                    showPage(e, page);
                    pageCameFrom_ = Mode::Search;
                    mode_ = Mode::Page;
                    break;
                }
            }
            if (button(e, bigHome_, released)) {
                mode_ = Mode::Browser;
                if (!pages_.empty()) showPage(e, pages_.front());
            }
            break;
        }
        case Mode::MailList: {
            draw(e, mailHeading_);
            // (Games 10 and 11: without a signal (the phone's second setting) only the
            // messages marked opened are listed; a message opened while it is off is marked and its flag set, while it
            // is on neither.)
            const bool openedOnlyNow = withoutSignal(e);
            std::vector<std::string> headings;
            std::vector<size_t> listedMail;
            for (size_t i = 0; i < mail_.size(); ++i) {
                if (openedOnlyNow && !mail_[i].opened) continue;
                headings.push_back(e.text(mail_[i].heading));
                listedMail.push_back(i);
            }
            if (opening_ < 0) listButtons(headings.size());
            // As in the original: the message picked shows its opened envelope for a moment, and then
            // it opens. Nothing else in the list answers meanwhile.
            const int picked = list(headings, true);
            if (opening_ < 0 && picked >= 0) {
                opening_ = picked;
                openingAtMs_ = onlineMs_;
            } else if (opening_ >= 0 && onlineMs_ - openingAtMs_ >= kOpeningMs) {
                const size_t which = size_t(opening_) < listedMail.size() ? listedMail[size_t(opening_)] : mail_.size();
                if (which < mail_.size()) {
                    Mail& m = mail_[which];
                    if (!openedOnlyNow) {
                        m.opened = true;
                        if (m.flag != -1) e.setFlag(m.flag, 1);
                    }
                    showPage(e, m.body, Rect{});
                    pageCameFrom_ = Mode::MailList;
                    mode_ = Mode::Message;
                }
                opening_ = -1;
            }
            if (button(e, bigBack_, released)) {
                if (autoDialPhone) goHome();
                else mode_ = Mode::Online;
            }
            break;
        }
        default:
            break;
    }
}

}  // namespace krol::game

#ifdef KROL_ENGINE_QUERY
#include "../testaids/phone.inc"
#endif
