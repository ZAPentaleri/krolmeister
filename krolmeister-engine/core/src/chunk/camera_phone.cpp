// Part of the Krolmeister Project (2019-2026).

// The cell phone with a camera, first met in game 13. Its keypad, calls
// and directory work as the earlier phone's; it adds a camera. The camera's viewfinder is moved over the scene
// and a click takes a picture; a picture that shows one of the game's marked subjects sets that subject's flag,
// and sending it to the person the subject names sets another. The three keys under the screen change their
// use from screen to screen, as the labels above them show. The layout of the phone's chunk, to its last byte, and
// what the screens do are game 13's, key by key and screen by screen.

#include "phone.h"

#include <algorithm>

#include "engine.h"

namespace krol::game {

namespace {

// Where the later layout differs from the earlier one, and what follows the keypad.
constexpr size_t kHeaderImageAt = 0, kSourceAt = 39, kPlaceAt = 71, kExtraImageAt = 311, kCloseLooksAt = 381;
constexpr size_t kZeroKeyAt = 991, kKeySize = 65, kKeyCount = 15, kCameraAt = 1966;
constexpr size_t kStarKey = 9, kZeroKey = 10, kHashKey = 11;
constexpr size_t kContactSize = 41, kSubjectSize = 24;
constexpr size_t kSoftKeys = 3;  // the three keys under the screen: left, middle, right
constexpr int kKeyChannel = 104;
constexpr int kVoiceChannel = 102;
constexpr uint32_t kLongestStepMs = 20000;
constexpr uint16_t kListedTag = 10;

}  // namespace

bool Phone::loadCameraPhone(const Bytes& chunk, const Rect& viewport) {
    if (chunk.size() < kCameraAt + 2000) return false;
    In in(chunk);
    Phone p;  // read into a fresh phone first, so that a chunk of another form leaves this one as it was
    p.cameraPhone_ = true;
    p.viewport_ = viewport;
    in.seek(kHeaderImageAt);
    p.image_ = in.name();
    in.seek(kSourceAt);
    p.source_ = in.rect();
    in.seek(kPlaceAt);
    p.place_ = in.rect().moved(viewport.left, viewport.top);
    in.seek(kExtraImageAt);
    p.extraImage_ = in.name();
    in.seek(kCloseLooksAt);
    for (Rect& look : p.closeLook_) look = in.rect();
    p.closePlace_ = in.rect();

    // The keys: the digits zero to nine, the star and the hash, then the three under the screen.
    auto key = [&](size_t entry) {
        in.seek(kZeroKeyAt + entry * kKeySize);
        Key k;
        k.lit = in.rect();
        k.place = in.rect();
        k.sound = in.name();
        return k;
    };
    for (size_t i = 0; i < kStarKey; ++i) p.keys_[i] = key(i + 1);
    p.keys_[kStarKey] = key(10);
    p.keys_[kZeroKey] = key(0);
    p.keys_[kHashKey] = key(11);
    for (size_t i = 0; i < kSoftKeys; ++i) p.buttons_[i] = key(12 + i);
    in.seek(kZeroKeyAt + kKeyCount * kKeySize);

    // The camera, and the screen's pictures in the second sheet: a plain background, then the welcome and the
    // notices (sent, no pictures, camera full, delete?, deleted).
    p.helpArea_ = in.rect();  // (game 13: the help page's area, its top set below)
    p.textArea_ = p.helpArea_;
    const int32_t textX = in.s32(), textY = in.s32();
    p.cameraImage_ = in.name();
    p.cameraSound_ = in.name();
    p.pictureArea_ = in.rect();
    p.mostPictures_ = in.u16();
    for (Rect* tile : {&p.plainTile_, &p.welcomeTile_, &p.sentTile_, &p.noPicturesTile_, &p.fullTile_, &p.deleteTile_, &p.deletedTile_}) {
        *tile = in.rect();
    }
    p.lcd_ = in.rect();
    p.screenArea_ = p.lcd_;
    p.typedX_ = textX;
    p.typedY_ = textY;
    // The labels over the three keys: camera, dial, menu, directory, delete, send, yes, no.
    for (Label* l : {&p.camLabel_, &p.dialingLabel_, &p.menuLabel_, &p.dirLabel_, &p.delLabel_, &p.sendLabel_, &p.yesLabel_, &p.noLabel_}) {
        l->picture = in.rect();
        l->place = in.rect();
    }
    for (std::string& line : p.noSignalLines_) line = in.name(20);
    p.helpSound_ = in.name();
    p.helpButton_.rest = in.rect();
    p.helpButton_.lit = in.rect();
    p.helpButton_.place = in.rect();
    p.helpText_ = in.name();
    p.signal_.picture = in.rect();
    p.signalLow_ = in.rect();
    p.signal_.place = in.rect();
    p.battery_.picture = in.rect();
    p.batteryLowLook_ = in.rect();
    p.battery_.place = in.rect();
    p.callTile_ = in.rect();
    // (Games 13 to 15: the picture shown while the dial-again voice is said, at the
    // screen's place, which the next rectangle gives again: the same place as the screen's, in every title.)
    p.noAnswerTile_ = in.rect();
    in.rect();
    in.skip(8);
    p.bigSource_ = in.rect();
    p.bigArea_ = in.rect().clipped(p.place_);
    p.listArrow_ = in.rect();
    p.arrow_ = p.listArrow_;
    p.listCursor_ = in.rect();  // (the list arrow's place for the first row; see the directory)
    auto three = [&]() {
        Button b;
        b.rest = in.rect();
        b.lit = in.rect();
        b.place = in.rect();
        return b;
    };
    p.smallBack_ = three();
    // (Game 13: the help page's text starts two pixels below the small back button's place.)
    if (!p.smallBack_.place.empty()) p.helpArea_.top = p.smallBack_.place.bottom + 1;
    p.listUp_ = three();
    p.listDown_ = three();
    p.viewPictures_ = three();
    p.mailButton_ = three();
    p.browserButton_ = three();
    p.scrollUp_ = three();
    p.scrollDown_ = three();
    p.bigBack_ = three();
    p.searchButton_ = three();
    p.bigHome_ = three();
    p.back_ = p.smallBack_;
    auto heading = [&](Label& l) {
        l.picture = in.rect();
        l.place = in.rect();
    };
    heading(p.searchHeading_);
    p.mailIcon_ = in.rect();
    p.mailOpenedIcon_ = in.rect();
    heading(p.mailHeading_);
    heading(p.browserHeading_);
    // The message and the link the phone starts with.
    p.firstMail_[0] = in.name();
    p.firstMail_[1] = in.name();
    in.skip(4);
    p.firstLink_ = in.name();
    p.firstLinkPage_ = in.s16();
    in.skip(4);
    // (Games 13 to 15: the help page's, the web page's and the e-mail message's
    // backgrounds, each blue, green and red.)
    for (uint32_t& color : p.textColors_) {
        const uint8_t b = in.u8(), g = in.u8(), r = in.u8();
        color = rgb(r, g, b);
    }
    p.textColorsRead_ = true;
    p.font_ = in.u16();
    p.webFont_ = in.u16();
    p.ringSound_ = in.name();
    p.pickUpSound_ = in.name();
    p.dialAgainSound_ = in.name();
    const uint16_t contacts = in.u16();
    if (in.remaining() < size_t(contacts) * kContactSize + 2) return false;
    for (uint16_t i = 0; i < contacts; ++i) {
        Contact c;
        c.tag = in.u16();
        for (uint8_t& d : c.digits) d = in.u8();
        c.name = in.name(20);
        c.scene = in.u16();
        c.sceneWord = in.u16();
        c.flag = in.s16();
        c.value = in.s16();
        if (!c.name.empty()) p.firstContacts_.push_back(c);
    }
    // The subjects the camera can take, each with the flag taking it sets, the flag sending it sets, and the row
    // of the directory it must be sent to.
    const uint16_t subjects = in.u16();
    if (in.remaining() != size_t(subjects) * kSubjectSize) return false;
    for (uint16_t i = 0; i < subjects; ++i) {
        Subject s;
        s.scene = in.s16();
        s.area = in.rect();
        s.takenFlag = in.s16();
        s.sentFlag = in.s16();
        s.sendTo = in.s16();
        p.subjects_.push_back(s);
    }
    // (The web pages, read from their own chunk, are kept.)
    p.pagesImage_ = pagesImage_;
    p.pages_ = pages_;
    *this = std::move(p);
    resetContacts();
    resetCameraPhone();
    return true;
}

void Phone::resetCameraPhone() {
    if (!cameraPhone_) return;
    pictures_.clear();
    shownPicture_ = 0;
    batteryLow_ = noSignal_ = false;
    if (!firstMail_[0].empty()) addMail(firstMail_[0], firstMail_[1], -1);
    if (!firstLink_.empty()) addLink(firstLink_, firstLinkPage_, -1);
    news_ = 0;  // what the phone starts with is not news
}

void Phone::tile(Engine& e, const Rect& source) const {
    if (extra_ && !source.empty()) blit(e.screen_, lcd_.left, lcd_.top, *extra_, source, e.screen_.bounds());
}

// One of the three keys under the screen: lit under the pointer, true when a press ends on it.
bool Phone::softKey(Engine& e, size_t which, bool released) {
    const Key& k = buttons_[which];
    if (!k.place.contains(e.pointerX_, e.pointerY_)) return false;
    e.pointerOver_ = true;
    if (extra_) blit(e.screen_, k.place.left, k.place.top, *extra_, k.lit, e.screen_.bounds());
    if (released) e.playSound(k.sound, kKeyChannel, 1, 100);
    return released;
}

void Phone::notice(const Rect& tileSource, Mode then) {
    noticeTile_ = tileSource;
    afterNotice_ = then;
    mode_ = Mode::Notice;
    modeMs_ = 0;
}

// The viewfinder: the size of a picture, centered on the pointer and kept inside the view.
Rect Phone::cameraBox(const Engine& e) const {
    const int32_t w = std::min(pictureArea_.width(), viewport_.width()), h = std::min(pictureArea_.height(), viewport_.height());
    const int32_t cx = std::clamp(e.pointerX_, viewport_.left + w / 2, viewport_.right - (w - w / 2));
    const int32_t cy = std::clamp(e.pointerY_, viewport_.top + h / 2, viewport_.bottom - (h - h / 2));
    return Rect{cx - w / 2, cy - h / 2, cx - w / 2 + w, cy - h / 2 + h};
}

void Phone::takePicture(Engine& e, const Rect& shot) {
    Picture pic;
    auto image = std::make_shared<Surface>(shot.width(), shot.height());
    blit(*image, 0, 0, e.behind_, shot, image->bounds());
    pic.image = image;
    // The shot in the scene's picture: every marked subject of this scene wholly inside it is taken.
    const Rect inScene = shot.moved(-viewport_.left, -viewport_.top + int32_t(e.currentScene().verticalOffset));
    const int32_t scene = int32_t(e.currentScene().scene);
    for (size_t i = 0; i < subjects_.size(); ++i) {
        const Subject& s = subjects_[i];
        if (s.scene != scene || s.area.left < inScene.left || s.area.top < inScene.top || s.area.right > inScene.right ||
            s.area.bottom > inScene.bottom) {
            continue;
        }
        pic.subjects.push_back(int16_t(i));
        if (s.takenFlag != -1) e.setFlag(s.takenFlag, 1);
    }
    e.log("phone: a picture is taken, with " + std::to_string(pic.subjects.size()) + " marked subjects");
    pictures_.push_back(std::move(pic));
    shownPicture_ = pictures_.size() - 1;
}

// Sends the picture showing to the person on that row of the directory: each subject in it meant for that row
// sets its flag.
void Phone::sendPicture(Engine& e, size_t row) {
    sending_ = false;
    if (shownPicture_ >= pictures_.size()) return;
    Picture& pic = pictures_[shownPicture_];
    pic.sent = true;
    for (int16_t i : pic.subjects) {
        if (i < 0 || size_t(i) >= subjects_.size()) continue;
        const Subject& s = subjects_[size_t(i)];
        if (s.sendTo == int16_t(row) && s.sentFlag != -1) e.setFlag(s.sentFlag, 1);
    }
    e.log("phone: the picture is sent to row " + std::to_string(row) + " of the directory");
    notice(sentTile_, Mode::Pictures);
}

void Phone::tickCamera(Engine& e, bool released) {
    const Rect box = cameraBox(e);
    cameraX_ = (box.left + box.right) / 2;
    cameraY_ = (box.top + box.bottom) / 2;
    if (cameraLook_) {
        blit(e.screen_, box.left + (box.width() - cameraLook_->width) / 2, box.top + (box.height() - cameraLook_->height) / 2,
             *cameraLook_, cameraLook_->bounds(), viewport_);
    }
    if (rightReleased_) {
        mode_ = Mode::Home;
        return;
    }
    if (!released) return;
    e.playSound(cameraSound_, kKeyChannel, 1, 100);
    takePicture(e, box);
    mode_ = Mode::Pictures;
}

void Phone::tickCameraPhone(Engine& e, uint32_t deltaMs, bool released) {
    modeMs_ += deltaMs;
    if (mode_ == Mode::Camera) {
        tickCamera(e, released);
        return;
    }
    if (big()) {
        onlineMs_ += deltaMs;
        tickOnline(e, released);
        return;
    }
    const Fonts& fonts = e.fonts();
    const size_t font = std::min<size_t>(font_, fonts.count() ? fonts.count() - 1 : 0);
    const int32_t lineHeight = fonts.count() ? fonts.lineHeight(font) : 12;
    const int32_t px = e.pointerX_, py = e.pointerY_;
    auto label = [&](const Label& what, const Label& at) {
        if (extra_) blit(e.screen_, at.place.left, at.place.top, *extra_, what.picture, e.screen_.bounds());
    };
    auto drawButton = [&](const Button& b) { return button(e, b, released); };
    // (Game 13: a digit starts a fresh number from the phone's other screens too, its keys
    // being enabled there, the calling and its notices among them; they are off only on the browser, search and
    // e-mail screens, which are drawn on the big screen, handled above.)
    const bool keypad = mode_ == Mode::Home || mode_ == Mode::Dialing || e.form<PhoneForm>(Layout::phoneForm) == PhoneForm::cameraPhoneAutoDial;
    tile(e, plainTile_);

    // What each of the three keys does on this screen (empty: nothing).
    std::array<const Label*, kSoftKeys> labels{};
    switch (mode_) {
        case Mode::Home:
            // (Game 13: the battery shows its second picture whenever it is low.)
            if (e.form<PhoneForm>(Layout::phoneForm) == PhoneForm::cameraPhoneAutoDial && batteryLow_) {
                if (extra_) blit(e.screen_, battery_.place.left, battery_.place.top, *extra_, batteryLowLook_, e.screen_.bounds());
            } else {
                draw(e, battery_);
            }
            if (extra_) blit(e.screen_, signal_.place.left, signal_.place.top, *extra_, noSignal_ ? signalLow_ : signal_.picture, e.screen_.bounds());
            // (Game 13: with no signal the three status lines are written first, when the
            // first is not empty, and the welcome picture is then drawn as it is with a signal, over them where the
            // two meet.)
            if (noSignal_ && (e.form<PhoneForm>(Layout::phoneForm) != PhoneForm::cameraPhoneAutoDial || (!noSignalLines_.empty() && !noSignalLines_.front().empty()))) {
                int32_t y = lcd_.top + lineHeight * 2;
                for (const std::string& line : noSignalLines_) {
                    const int32_t w = fonts.width(font, line);
                    fonts.draw(e.screen_, font, lcd_.left + (lcd_.width() - w) / 2, y, line, lcd_);
                    y += lineHeight + 2;
                }
            }
            if (!noSignal_ || e.form<PhoneForm>(Layout::phoneForm) == PhoneForm::cameraPhoneAutoDial) tile(e, welcomeTile_);
            labels = {&camLabel_, &menuLabel_, &dirLabel_};
            if (!noSignal_ && drawButton(helpButton_)) {
                if (e.form<PhoneForm>(Layout::phoneForm) == PhoneForm::cameraPhoneAutoDial && !helpArea_.empty()) {
                    // (Game 13: help is a page of the small screen, its text laid out in its
                    // own area, with the phone's keys and keypad still at work. The text's face is the phone's second
                    // face, the web side's, the one the page step and the tall pages use.)
                    openHelp(e);
                    return;
                }
                showPage(e, helpText_, Rect{});
                pageCameFrom_ = Mode::Home;
                mode_ = Mode::Page;
                return;
            }
            break;
        case Mode::Dialing:
            labels = {&dialingLabel_, &delLabel_, &dirLabel_};
            fonts.draw(e.screen_, font, typedX_, typedY_, typed(), lcd_);
            break;
        case Mode::Ringing:
            tile(e, callTile_);
            if (callStep(e)) return;
            break;
        case Mode::NoAnswer:
            tile(e, noAnswerTile_);
            if (!e.soundPlaying(kVoiceChannel) || modeMs_ >= kLongestStepMs) {
                typed_.clear();
                mode_ = Mode::Home;
            }
            break;
        case Mode::Directory: {
            const std::vector<size_t> shown = listed(e);
            if (chosen_ >= contacts_.size() && !shown.empty()) chosen_ = shown.front();
            // (Game 13: buttons 17 and 18 scroll the list by one entry, and only when it can: 17
            // while its top is above the first entry, 18 while entries lie below the last row. The mark keeps to its
            // entry, moving a row with it; only when it sits on the edge row (the last for 17, the first for 18) does
            // the choice become the entry now under it, its number copied into the number typed.)
            const bool autoDialPhone = e.form<PhoneForm>(Layout::phoneForm) == PhoneForm::cameraPhoneAutoDial;
            // (Games 13 to 15: the rows are laid out from the list arrow's place: each as tall
            // as the arrow and 8 more, the first starting 5 above the arrow, from 5 right of the arrow to 30 short
            // of the screen's text area's right edge, as many as start that step above the area's bottom; a name is
            // written at its row's left, standing on the row's bottom. The arrow is drawn at its place moved down
            // a row's height for each row the choice lies below the first, and a pixel lower still from the list's
            // opening until the choice is moved by a click or a scroll.)
            const int32_t step = listCursor_.height() + 8;
            std::vector<Rect> rowPlaces;
            if (!listCursor_.empty()) {
                for (int32_t top = listCursor_.top - 5; top + step < textArea_.bottom; top += step) {
                    rowPlaces.push_back({listCursor_.right + 5, top, textArea_.right - 30, top + step});
                }
            }
            // (Game 13: while a picture is being sent up and down are hidden.)
            if (autoDialPhone && !sending_ && !shown.empty()) {
                const size_t rows = !rowPlaces.empty() ? rowPlaces.size() : size_t(std::max<int32_t>((lcd_.bottom - lcd_.top - 6) / (lineHeight + 2), 1));
                const size_t mark = size_t(std::find(shown.begin(), shown.end(), chosen_) - shown.begin());
                const size_t row = mark >= listScroll_ ? mark - listScroll_ : 0;
                if (drawButton(listUp_) && listScroll_ > 0) {
                    --listScroll_;
                    arrowNudge_ = 0;
                    if (row + 1 >= rows) chooseListed(shown, listScroll_ + rows - 1);
                }
                if (drawButton(listDown_) && listScroll_ + rows < shown.size()) {
                    ++listScroll_;
                    arrowNudge_ = 0;
                    if (row == 0) chooseListed(shown, listScroll_);
                }
            }
            int32_t y = lcd_.top + 6;
            rowsShown_.clear();
            for (size_t n = autoDialPhone ? listScroll_ : 0; n < shown.size(); ++n) {
                const size_t i = shown[n];
                if (!rowPlaces.empty()) {
                    const size_t r = rowsShown_.size();
                    if (r >= rowPlaces.size()) break;
                    const Rect& row = rowPlaces[r];
                    rowsShown_.emplace_back(i, row);
                    if (row.contains(px, py)) {
                        e.pointerOver_ = true;
                        if (released) {
                            chosen_ = i;
                            arrowNudge_ = 0;
                        }
                    }
                    if (i == chosen_ && extra_) {
                        blit(e.screen_, listCursor_.left, listCursor_.top + step * int32_t(r) + arrowNudge_, *extra_, listArrow_, e.screen_.bounds());
                    }
                    fonts.draw(e.screen_, font, row.left, row.bottom, contacts_[i].name, lcd_, true);
                    continue;
                }
                if (y + lineHeight > lcd_.bottom) break;
                const Rect row{lcd_.left, y, lcd_.right, y + lineHeight + 2};
                rowsShown_.emplace_back(i, row);
                if (row.contains(px, py)) {
                    e.pointerOver_ = true;
                    if (released) chosen_ = i;
                }
                if (i == chosen_ && extra_) blit(e.screen_, lcd_.left + 4, y + 2, *extra_, listArrow_, e.screen_.bounds());
                fonts.draw(e.screen_, font, lcd_.left + 14, y, contacts_[i].name, lcd_);
                y += lineHeight + 2;
            }
            labels = {&dialingLabel_, nullptr, sending_ ? &sendLabel_ : nullptr};
            // (Game 13: the directory's keys are dial and the menu, the right one unused; while a
            // picture is being sent only the right one, send.)
            if (autoDialPhone) labels = sending_ ? std::array<const Label*, kSoftKeys>{nullptr, nullptr, &sendLabel_}
                                       : std::array<const Label*, kSoftKeys>{&dialingLabel_, &menuLabel_, nullptr};
            if (drawButton(smallBack_)) {
                // (Game 13: back ends a send under way and goes home, the number cleared.)
                mode_ = sending_ && !autoDialPhone ? Mode::Pictures : Mode::Home;
                if (autoDialPhone) typed_.clear();
                sending_ = false;
                return;
            }
            break;
        }
        case Mode::Online:
            // (Game 13: view pictures clears the number; e-mail shows its list from the top.)
            if (drawButton(viewPictures_)) {
                mode_ = Mode::Pictures;
                if (e.form<PhoneForm>(Layout::phoneForm) == PhoneForm::cameraPhoneAutoDial) typed_.clear();
            }
            if (drawButton(mailButton_)) {
                mode_ = Mode::MailList;
                bigListTop_ = 0;
            }
            // (Game 13: the browser's item is disabled at the phone's set-up and never shown, so
            // its browser and search screens are never reached; the right key opens the directory while there is a
            // signal.)
            if (e.form<PhoneForm>(Layout::phoneForm) == PhoneForm::cameraPhoneAutoDial) {
                if (!noSignal_) labels = {nullptr, nullptr, &dirLabel_};
            } else if (drawButton(browserButton_)) {
                mode_ = Mode::Browser;
                if (!pages_.empty()) showPage(e, pages_.front());
            }
            if (drawButton(smallBack_)) mode_ = Mode::Home;
            break;
        case Mode::Help: {
            // (Game 13: the help page on the small screen; up and down move it by the step the
            // later phone's pages take, back goes home, the keys are dial, the menu and the directory.)
            const size_t pageFont = std::min<size_t>(webFont_, fonts.count() ? fonts.count() - 1 : 0);
            const int32_t pageLine = fonts.count() ? fonts.lineHeight(pageFont) : 12;
            fillTextArea(e, helpArea_, 0);
            if (pageText_) blit(e.screen_, helpArea_.left, helpArea_.top - pageScroll_, *pageText_, pageText_->bounds(), helpArea_);
            const int32_t most = std::max(pageHeight_ - helpArea_.height(), 0);
            const int32_t step = pageLine + pageLine / 4 + std::min(pageHeight_ / 10, helpArea_.height() - 30);
            if (drawButton(listUp_)) pageScroll_ = std::max(pageScroll_ - step, 0);
            if (drawButton(listDown_)) pageScroll_ = std::min(pageScroll_ + step, most);
            labels = {&dialingLabel_, &menuLabel_, &dirLabel_};
            if (drawButton(smallBack_)) {
                mode_ = Mode::Home;
                typed_.clear();
                return;
            }
            break;
        }
        case Mode::Pictures:
            if (pictures_.empty()) {
                tile(e, noPicturesTile_);
            } else {
                shownPicture_ = std::min(shownPicture_, pictures_.size() - 1);
                const Surface& image = *pictures_[shownPicture_].image;
                blit(e.screen_, lcd_.left + pictureArea_.left, lcd_.top + pictureArea_.top, image, image.bounds(), lcd_);
                if (shownPicture_ > 0 && drawButton(listUp_)) --shownPicture_;
                if (shownPicture_ + 1 < pictures_.size() && drawButton(listDown_)) ++shownPicture_;
            }
            labels = {&camLabel_, pictures_.empty() ? nullptr : &delLabel_, pictures_.empty() ? nullptr : &sendLabel_};
            if (drawButton(smallBack_)) mode_ = Mode::Home;
            break;
        case Mode::DeleteAsk:
            tile(e, deleteTile_);
            labels = {nullptr, &yesLabel_, &noLabel_};
            break;
        case Mode::Notice:
            tile(e, noticeTile_);
            if (released && modeMs_ > 0) {
                mode_ = afterNotice_;
                return;
            }
            break;
        default:
            break;
    }
    // The labels at their places over the keys: the left, middle and right places are the camera's, the menu's and
    // the directory's.
    // (Game 13: each label is drawn at its own place.)
    const std::array<const Label*, kSoftKeys> places{&camLabel_, &menuLabel_, &dirLabel_};
    for (size_t i = 0; i < kSoftKeys; ++i) {
        if (labels[i]) label(*labels[i], e.form<PhoneForm>(Layout::phoneForm) == PhoneForm::cameraPhoneAutoDial ? *labels[i] : *places[i]);
    }

    // The keypad.
    for (size_t k = 0; k < keys_.size(); ++k) {
        if (!keys_[k].place.contains(px, py)) continue;
        e.pointerOver_ = true;
        if (extra_) blit(e.screen_, keys_[k].place.left, keys_[k].place.top, *extra_, keys_[k].lit, e.screen_.bounds());
        if (released && keypad && !noSignal_) press(e, k);
        else if (released) e.playSound(keys_[k].sound, kKeyChannel, 1, 100);
    }
    // The three keys under the screen.
    for (size_t i = 0; i < kSoftKeys; ++i) {
        if (!softKey(e, i, released) || !labels[i]) continue;
        const Label* l = labels[i];
        if (l == &camLabel_) {
            if (pictures_.size() >= mostPictures_) {
                notice(fullTile_, mode_);
            } else {
                mode_ = Mode::Camera;
                e.log("phone: the camera is up");
            }
        } else if (l == &menuLabel_) {
            mode_ = Mode::Online;
        } else if (l == &dirLabel_) {
            mode_ = Mode::Directory;
            arrowNudge_ = 1;
            sending_ = false;
            chosen_ = contacts_.size();
            listScroll_ = 0;
            typed_.clear();
        } else if (l == &dialingLabel_) {
            if (mode_ == Mode::Directory && chosen_ < contacts_.size()) {
                typeNumberOf(chosen_);
                sending_ = false;
                calling_ = chosen_;
            }
            if (!typed_.empty() && !noSignal_) placeCall(e);
        } else if (l == &delLabel_) {
            if (mode_ == Mode::Pictures) {
                mode_ = Mode::DeleteAsk;
            } else if (!typed_.empty()) {
                typed_.pop_back();
                if (typed_.empty()) mode_ = Mode::Home;
            }
        } else if (l == &sendLabel_) {
            if (mode_ == Mode::Pictures) {
                mode_ = Mode::Directory;
                arrowNudge_ = 1;
                sending_ = true;
                chosen_ = contacts_.size();
            } else if (mode_ == Mode::Directory) {
                const std::vector<size_t> shown = listed(e);
                const auto row = std::find(shown.begin(), shown.end(), chosen_);
                if (row != shown.end()) sendPicture(e, size_t(row - shown.begin()));
            }
        } else if (l == &yesLabel_) {
            if (shownPicture_ < pictures_.size()) pictures_.erase(pictures_.begin() + std::ptrdiff_t(shownPicture_));
            if (shownPicture_ > 0 && shownPicture_ >= pictures_.size()) --shownPicture_;
            notice(deletedTile_, Mode::Pictures);
        } else if (l == &noLabel_) {
            mode_ = Mode::Pictures;
        }
        break;
    }
}

}  // namespace krol::game

#ifdef KROL_ENGINE_QUERY
#include "../testaids/camera_phone.inc"
#endif
