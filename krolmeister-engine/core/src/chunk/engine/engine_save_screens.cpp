// Part of the Krolmeister Project (2019-2026).

#include "engine_internal.h"

#include <tuple>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cctype>
#include <cstring>
#include <ctime>

#include "../../game/picture_files.h"
#include "../records/records.h"

namespace krol::game {

// ── saved games by name ─────────────────────────────────────────────────

namespace {

// Saved games kept only while Krolmeister runs: what the engine uses until the platform gives it a store.
class MemorySaveStore : public SaveStore {
public:
    std::vector<std::string> names() override {
        std::vector<std::string> out;
        for (auto it = order_.rbegin(); it != order_.rend(); ++it) out.push_back(*it);
        return out;
    }
    bool read(const std::string& name, Bytes& out) override {
        const auto found = saves_.find(name);
        if (found == saves_.end()) return false;
        out = found->second;
        return true;
    }
    bool write(const std::string& name, const Bytes& data) override {
        saves_[name] = data;
        order_.erase(std::remove(order_.begin(), order_.end(), name), order_.end());
        order_.push_back(name);
        return true;
    }
    bool writePicture(const std::string& name, const Bytes& data) override {
        if (data.empty()) pictures_.erase(name);
        else pictures_[name] = data;
        return true;
    }
    bool readPicture(const std::string& name, Bytes& out) override {
        const auto found = pictures_.find(name);
        if (found == pictures_.end()) return false;
        out = found->second;
        return true;
    }

private:
    std::map<std::string, Bytes> saves_, pictures_;
    std::vector<std::string> order_;  // oldest first
};

// Emulating the original's save screen: a name's greatest length, how long "game saved"
// shows, and how many saved games the list will show.
constexpr size_t kLongestName = 32;
constexpr uint32_t kSavedNoticeMs = 2000;
constexpr size_t kMostListed = 35;
// (Games 3 to 7) The slot form's LOAD chunk up to its notice picture: game 2's 1773 bytes with the picture's name 23
// longer.
constexpr size_t kSlotNoticeFormSize = 1773 + 23;

}  // namespace

void Engine::setSaveStore(std::shared_ptr<SaveStore> store) {
    saves_ = store ? std::move(store) : std::make_shared<MemorySaveStore>();
    // (The title's book of awards beside its saves, where they are files.)
    awards_.setFolder(saves_->folder());
    // A second chance kept from an earlier run is offered again.
    Bytes kept;
    if (saves_->read(kSecondChanceName, kept)) secondChance_ = std::move(kept);
    // (Games 1 to 15: the original reads its settings file's won line once, at its start; Krolmeister's
    // store keeps it in its place.)
    Bytes won;
    wonMark_ = saves_->read(kWonMarkName, won) && !won.empty() && won[0] != 0;
}

// The saved games the player may see, newest first.
std::vector<std::string> Engine::savedNames() const {
    std::vector<std::string> out;
    for (const std::string& name : saves_->names()) {
        if (!name.empty() && name[0] != kSecondChanceName[0]) out.push_back(name);
    }
    return out;
}

namespace {
// A date or a time written by the system's date and time pictures, as the system's writers take them: d and dd the
// day, M and MM the month, yy and yyyy the year, h and hh the hour of twelve, H and HH of twenty-four, m and mm the
// minute, s and ss the second, t and tt the mark of the day (the system's own: the English locale's "A"/"AM" and
// "P"/"PM"); text in single quotes, and any other character, as it stands.
std::string pictured(const std::string& picture, const std::tm& t) {
    std::string out;
    for (size_t i = 0; i < picture.size();) {
        const char c = picture[i];
        if (c == '\'') {
            const size_t end = picture.find('\'', i + 1);
            out += picture.substr(i + 1, (end == std::string::npos ? picture.size() : end) - i - 1);
            i = end == std::string::npos ? picture.size() : end + 1;
            continue;
        }
        size_t n = 1;
        while (i + n < picture.size() && picture[i + n] == c) ++n;
        const auto number = [&](int v, size_t width) {
            std::string s = std::to_string(v);
            while (s.size() < width) s.insert(s.begin(), '0');
            out += s;
        };
        const int hour12 = t.tm_hour % 12 == 0 ? 12 : t.tm_hour % 12;
        switch (c) {
            case 'd': number(t.tm_mday, n >= 2 ? 2 : 1); break;
            case 'M': number(t.tm_mon + 1, n >= 2 ? 2 : 1); break;
            case 'y': n >= 4 ? number(t.tm_year + 1900, 4) : number((t.tm_year + 1900) % 100, n >= 2 ? 2 : 1); break;
            case 'h': number(hour12, n >= 2 ? 2 : 1); break;
            case 'H': number(t.tm_hour, n >= 2 ? 2 : 1); break;
            case 'm': number(t.tm_min, n >= 2 ? 2 : 1); break;
            case 's': number(t.tm_sec, n >= 2 ? 2 : 1); break;
            case 't': out += n >= 2 ? (t.tm_hour < 12 ? "AM" : "PM") : (t.tm_hour < 12 ? "A" : "P"); break;
            default: out.append(n, c); break;
        }
        i += n;
    }
    return out;
}
}  // namespace

// (Games 16, 17 and 18: the load box writes a chosen game's file's last write, in local time,
// by the system's date writer with the original's date picture, then its time writer with the original's time picture,
// the two joined. The pictures are the original's text, from the package.)
std::string Engine::savedWhen(const std::string& name) {
    int64_t seconds = 0;
    if (!saves_ || !saves_->writtenAt(name, seconds)) return "";
    const std::string date = placedText("save-date", "date"), time = placedText("save-date", "time");
    if (date.empty() && time.empty()) return "";
    const std::time_t when = std::time_t(seconds);
    std::tm local{};
#if defined(_WIN32)
    localtime_s(&local, &when);
#else
    localtime_r(&when, &local);
#endif
    return pictured(date, local) + pictured(time, local);
}

// (Games 16, 17 and 18: the picture taken for a save is the game's picture as last drawn
// (the scene's own picture, under the interface), scaled by the one measure that fits it in 256 by 256 with its
// proportions kept (each side the scaled side cut to a whole number, at most 256), drawn smooth by Windows' own
// picture drawing (its default, bilinear), 24 bits a point. Krolmeister's game picture is the viewport of its
// screen.)
// A known discrepancy: the original draws the scaled picture with GDI+'s default bilinear smoothing into a 24-bit
// bitmap; Krolmeister's plain bilinear scaling below is approximately equivalent, not point-for-point (GDI+'s own
// weights are not matched). DD-043 accepts this.
void Engine::takeSavePicture() {
    const Rect v = boot_.viewport.clipped(screen_.bounds());
    const int32_t w = v.width(), h = v.height();
    savePicture_.reset();
    if (w <= 0 || h <= 0) return;
    const float scale = std::min(float(256.0 / double(w)), float(256.0 / double(h)));
    const int32_t outW = std::min(256, int32_t(double(w) * double(scale))), outH = std::min(256, int32_t(double(h) * double(scale)));
    if (outW <= 0 || outH <= 0) return;
    auto out = std::make_shared<Surface>(outW, outH);
    const auto at = [&](int32_t x, int32_t y) {
        x = std::clamp(x, 0, w - 1);
        y = std::clamp(y, 0, h - 1);
        return screen_.pixels[size_t(v.top + y) * size_t(screen_.width) + size_t(v.left + x)];
    };
    for (int32_t y = 0; y < outH; ++y) {
        const double sy = (y + 0.5) * double(h) / double(outH) - 0.5;
        const int32_t y0 = int32_t(std::floor(sy));
        const double fy = sy - y0;
        for (int32_t x = 0; x < outW; ++x) {
            const double sx = (x + 0.5) * double(w) / double(outW) - 0.5;
            const int32_t x0 = int32_t(std::floor(sx));
            const double fx = sx - x0;
            const uint32_t p[4] = {at(x0, y0), at(x0 + 1, y0), at(x0, y0 + 1), at(x0 + 1, y0 + 1)};
            uint32_t c[3];
            for (int k = 0; k < 3; ++k) {
                const auto part = [&](uint32_t q) { return double((q >> (8 * k)) & 0xFF); };
                const double top = part(p[0]) * (1 - fx) + part(p[1]) * fx, bottom = part(p[2]) * (1 - fx) + part(p[3]) * fx;
                c[k] = uint32_t(std::lround(top * (1 - fy) + bottom * fy));
            }
            out->pixels[size_t(y) * size_t(outW) + size_t(x)] = rgb(c[0], c[1], c[2]);
        }
    }
    savePicture_ = std::move(out);
}

// (Games 16, 17 and 18: their Engine_LoadSave hands the interface its picture when asked:
// with no saved game chosen in the load box, the one taken for a save (none when none is held); else the chosen
// game's, read from its file, only when it is 256 by 154, and otherwise nothing is handed and the texture keeps what
// it showed. The interface's copy has no see-through points.)
void Engine::askLoadSavePicture() {
    if (loadChoice_.empty()) {
        loadSavePicture_ = savePicture_ ? std::make_shared<const Surface>(*savePicture_) : nullptr;
        return;
    }
    Bytes kept;
    if (!saves_ || !saves_->readPicture(loadChoice_, kept)) return;
    std::shared_ptr<Surface> picture = savePictureFrom(kept);
    if (picture && picture->width == 256 && picture->height == 154) loadSavePicture_ = std::move(picture);
}

// Krolmeister's own keeping of a save's picture: an uncompressed 24-bit bitmap file, its rows from the bottom.
Bytes Engine::savePictureBytes(const Surface& picture) {
    const std::string file = encodeBmp(picture);
    return Bytes(file.begin(), file.end());
}

std::shared_ptr<Surface> Engine::savePictureFrom(const Bytes& data) {
    if (data.size() < 54 || data[0] != 'B' || data[1] != 'M') return nullptr;
    const auto get32 = [&](size_t at) {
        return uint32_t(data[at]) | uint32_t(data[at + 1]) << 8 | uint32_t(data[at + 2]) << 16 | uint32_t(data[at + 3]) << 24;
    };
    const uint32_t start = get32(10), w = get32(18), h = get32(22);
    if (data[28] != 24 || w == 0 || h == 0 || w > 4096 || h > 4096) return nullptr;
    const uint32_t row = (w * 3 + 3) & ~3u;
    if (start > data.size() || uint64_t(row) * h > data.size() - start) return nullptr;
    auto out = std::make_shared<Surface>(int32_t(w), int32_t(h));
    for (uint32_t y = 0; y < h; ++y) {
        const uint8_t* from = &data[start + size_t(h - 1 - y) * row];
        for (uint32_t x = 0; x < w; ++x) out->pixels[size_t(y) * w + x] = rgb(from[x * 3 + 2], from[x * 3 + 1], from[x * 3]);
    }
    return out;
}

// The Load & Save screen: two backgrounds, four looks for each of five buttons (save, page up,
// page down, load, cancel), their places, the rows the names are written in, and the row a name
// is typed in. With it, the three questions the game asks before something would be lost.
void Engine::loadLoadSave(const std::vector<Chunk>& chunks) {
    // (game 16's load and save screens are panels of its interface archive; its boot file's LOAD
    // chunk names the saved games' files instead. They are run as panels: see engine_panels.cpp.)
    if (has(Feature::panelInterface)) return;
    // The boot's sounds loaded on channels 20 to 24 (GLOB, BULS, BUDE and BUOK), which the screens' buttons play: each
    // description's channel after its name (10 bytes in games 1 and 2, 33 in 3 to 15).
    BootData::LoadSaveScreen& sounds = boot_.loadSave;
    const size_t channelAt = recordUnits_.smallSizes() ? 10 : 33;
    for (const char* tag : {"GLOB", "BULS", "BUDE", "BUOK"}) {
        const Chunk* c = findChunk(chunks, tag);
        if (!c || c->data.size() < channelAt + 2) continue;
        const int channel = c->data[channelAt] | (c->data[channelAt + 1] << 8);
        if (channel >= 20 && channel <= 24) sounds.slotSounds[size_t(channel - 20)] = c->data;
    }
    if (const Chunk* dialogs = findChunk(chunks, "SDLG")) {
        In in(dialogs->data);
        // name(33) + source(16) + 3 place(48) + skip(16) + 3 lit(48) + 3 down(48) = 209 per dialog;
        // earlier engines have only one dialog, later ones three.
        constexpr size_t kQueryDialogSize = 33 + 16 + 48 + 16 + 48 + 48;
        for (BootData::QueryDialog& q : boot_.query) {
            if (in.remaining() < kQueryDialogSize) break;
            q.image = in.name();
            q.source = in.rect();
            for (Rect& r : q.place) r = in.rect();
            in.skip(16);  // the picture's area again
            for (Rect& r : q.lit) r = in.rect();
            for (Rect& r : q.down) r = in.rect();
        }
    }
    const Chunk* chunk = findChunk(chunks, "LOAD");
    if (!chunk) return;
    In in(chunk->data);
    in.units = recordUnits_;
    BootData::LoadSaveScreen& s = boot_.loadSave;
    s.image = in.name();
    // (Games 1 and 2: the picture's name in 10 bytes, the slots' file name,
    // the continue file's and the cheat file's, 10 bytes each, the ending in 5, the
    // picture's size; then the fonts (game 1 one, game 2 three: as it rests, under the pointer, switched off) and where
    // a name is written in its row, the part of the picture shown, the 22 buttons' places and pressed looks (game 1's
    // in 16-bit words; game 2's 32-bit, with lit and switched-off looks after them), the typing mark and its blink,
    // and the Cancel button's looks and places for each slot, its pressed look and (game 2) its lit look.)
    // (Game V01: game 1's form and screen, but the slots' file name is 6 bytes, and a slot's
    // name, kept in its saved game, takes at most 13 letters.)
    // (Games 3 to 7: game 2's form and screen with
    // the picture's name in 33 bytes, told by the chunk's size (1845 bytes; game 7's 1911); after game 2's last
    // rectangle the notice picture's name (33), in game 7 two texts of 33 (the name of a slot holding no game, and
    // the start of the name a slot so named is saved under), then the notice's part of its picture. Games 8
    // to 15 have the later form.)
    const bool slotsWithNotice = !recordUnits_.smallSizes() && has(Feature::slotScreenWithNotice) && chunk->data.size() >= kSlotNoticeFormSize;
    if ((recordUnits_.smallSizes() && has(Feature::slotSaveScreen)) || slotsWithNotice) {
        const bool first = has(Feature::slotScreenWithoutLitLooks);
        s.slots = true;
        s.slotsWithNotice = slotsWithNotice;
        s.slotFile = in.name(has(Feature::bootSummaryWithPalette) ? 6 : 10);
        s.nameLength = has(Feature::bootSummaryWithPalette) ? 13 : 22;
        in.skip(20 + 5 + 4);  // the continue and cheat files' names, the ending, the picture's size
        s.font = s.litFont = s.offFont = in.u16();
        if (!first) {
            s.litFont = in.u16();
            s.offFont = in.u16();
        }
        s.typingFont = s.litFont;
        s.textX = int16_t(in.u16());
        s.textY = int16_t(in.u16());
        s.source = in.rect();
        for (Rect& r : s.slotPlace) r = first ? in.rect16() : in.rect();
        for (Rect& r : s.slotDown) r = first ? in.rect16() : in.rect();
        if (!first) {
            for (Rect& r : s.slotLit) r = in.rect();
            for (Rect& r : s.slotOff) r = in.rect();
        }
        s.typingMark = in.rect();
        // (Game V01: no blink word; the typing mark is drawn with the row whenever it is
        // drawn, steadily.)
        s.blinks = has(Feature::typingMarkBlinks);
        if (s.blinks) s.blinkMs = std::max<uint16_t>(in.u16(), 1);
        for (Rect& r : s.cancelLook) r = in.rect();
        for (Rect& r : s.cancelPlace) r = in.rect();
        s.cancelDown = in.rect();
        if (!first) s.cancelLit = in.rect();
        // The sounds its buttons play are those the boot loads on channels 22 to 24 (BULS, BUDE and BUOK in both); in
        // games 3 to 7 on channels 20 and 23 (GLOB's and BUOK's): see above.
        // (Games 2 to 6: as the game starts, every slot whose file is not
        // there is made, holding no game and named with the original's text, from the package; so a slot holding no
        // game shows that name.)
        s.emptyName = placedText("load-save", "empty");
        if (!slotsWithNotice) return;
        in.skip(16);  // (a rectangle after the last look, named by no instruction: game 2's too)
        s.savedImage = in.name();
        if (chunk->data.size() >= kSlotNoticeFormSize + 3 * 33 + 16) {
            s.emptyName = in.name();
            s.unnamedName = in.name();
            s.nameLength = 32;
            s.enterSaves = true;
        }
        s.savedSource = in.rect();
        // (Games 6 and 7: the questions before a slot is replaced or loaded, the boot's second and third dialogs.)
        s.slotAsks = has(Feature::slotQuestions);
        return;
    }
    if (recordUnits_.smallSizes()) return;
    s.nextPagesImage = in.name();
    s.buttonsImage = in.name();
    for (size_t look = 0; look < 4; ++look) {
        for (auto& button : s.button) button.look[look] = in.rect();
    }
    for (auto& button : s.button) button.place = in.rect();
    for (Rect& row : s.row) row = in.rect();
    s.nameRow = in.rect();
    in.skip(20);  // a text key
    // The ending saved games had on disc: five bytes, or from game 15 a field of 32 (game 15's holds the start of
    // its saved games' file names; read off the data, whose fonts and picture name then fall into place).
    in.skip(has(Feature::saveScreenLongEnding) ? 32 : 5);
    s.font = in.u16();
    s.typingFont = in.u16();
    s.textX = int16_t(in.u16());
    s.textY = int16_t(in.u16());
    s.typingMark = in.rect();
    s.blinkMs = std::max<uint16_t>(in.u16(), 1);
    s.savedImage = in.name();
}

void Engine::openLoadSave() {
    saveName_.clear();
    savePage_ = 0;
    saveTyping_ = false;
    savedNoticeMs_ = 0;
    keyboardWanted_ = false;
    slotTyping_ = -1;
    slotPending_ = -1;
    slotAskedSave_ = slotAskedLoad_ = false;
    if (boot_.loadSave.slots) readSlotNames();
    openScreen(Screen::LoadSave);
}

// Krolmeister's own limit on a saved game's name (its store's, not the original's: the original's own refusals are
// made where the game's save screen or box takes the name), said to the player in Krolmeister's own words.
bool Engine::saveNameKept(const std::string& name) {
    const size_t most = saves_ ? saves_->longestName() : 0;
    if (most == 0 || name.size() <= most) return true;
    log("not saved: the name \"" + name + "\" is " + std::to_string(name.size()) + " bytes long; Krolmeister keeps at most " +
        std::to_string(most));
    showCaption("Not saved: the name is too long (at most " + std::to_string(most) + " bytes).");
    return false;
}

bool Engine::writeSave(const std::string& name) {
    if (!saveNameKept(name)) return false;
    if (saves_->write(name, save())) {
        log("saved as \"" + name + "\"");
        // (Games 16 to 18: a save keeps the picture taken for it, as held at the time
        // (none when none is held); Krolmeister keeps it beside the save, see SaveStore::writePicture.)
        if (has(Feature::savePictures) && !saves_->writePicture(name, savePicture_ ? savePictureBytes(*savePicture_) : Bytes())) {
            log("the saved game \"" + name + "\"'s picture could not be kept");
        }
        return true;
    }
    log("not saved: the saved game \"" + name + "\" could not be written");
    showCaption("Not saved: the saved game could not be written.");
    return false;
}

// Keeps the game under the name on the Load & Save screen, and shows "game saved".
void Engine::saveNamed() {
    if (!saveNameKept(saveName_)) return;
    // (Games 12 to 15: a save leaves the list as it stood, with no second look at the
    // saved games; the notice is shown over the list as it was before.)
    namesAtSave_ = savedNames();
    for (const std::unique_ptr<Record>& r : records_) {
        if (r->active && !r->done) r->beforeSave(*this);
    }
    if (!writeSave(saveName_)) return;
    unsaved_ = false;
    saveTyping_ = false;
    savedNoticeMs_ = kSavedNoticeMs;
}

// Brings back the game saved under the name on the Load & Save screen.
void Engine::loadNamed() {
    Bytes data;
    const std::string name = saveName_;
    keyboardWanted_ = false;
    if (!saves_->read(name, data)) {
        openScreen(Screen::Menu);
        return;
    }
    closeScreen();
    try {
        restore(data);
        gameUnderWay_ = true;
        log("loaded \"" + name + "\"");
    } catch (const Error& ex) {
        log("the saved game \"" + name + "\" could not be loaded: " + ex.what());
        openScreen(Screen::Menu);
    }
}

void Engine::startNewGame() {
    closeScreen();
    secondChance_.clear();
    // (Game 3: the game's start sets the movement setting on; a load in play keeps it.)
    // (Games 1 and 2: the same, and the start clears the arrow keys' word; see takeArrowKey. Games
    // 3 to 9 alike.)
    movementOff_ = false;
    arrowKeys_.on = false;
    start();
    gameUnderWay_ = true;
}

// Puts one of the three questions on screen. A game whose data has no such dialog is not asked.
void Engine::askQuery(int why) {
    queryFor_ = why;
    keyboardWanted_ = false;
    const std::string& image = boot_.query[queryDialog(why)].image;
    if (image.empty() || !resources_.has(image)) {
        answerQuery(0);
        return;
    }
    openScreen(Screen::Query);
}

// What each answer leads to, as in the original. Cancel always returns to the menu;
// No, except when leaving, returns to the Load & Save screen so that the game can be saved.
void Engine::answerQuery(int answer) {
    enum { kYes, kNo, kCancel };
    if (answer == kCancel) {
        openScreen(Screen::Menu);
        return;
    }
    switch (queryFor_) {
        case kAskExit:  // save before leaving?
            if (answer == kYes) openLoadSave();
            else quitAsked_ = true;
            break;
        case kAskNewGame:  // give up the game in play?
            if (answer == kYes) startNewGame();
            else openLoadSave();
            break;
        case kAskLoad:
        case kAskReplace:
            // (Games 6 and 7: Yes takes the screen back with the slot's button acting
            // again, its question now asked; No opens the screen afresh.)
            if (boot_.loadSave.slots) {
                if (answer != kYes) {
                    openLoadSave();
                    break;
                }
                openScreen(Screen::LoadSave);
                slotTyping_ = -1;
                keyboardWanted_ = false;
                const int pending = slotPending_;
                slotPending_ = -1;
                if (pending >= 0) slotAct(pending);
                break;
            }
            if (queryFor_ == kAskLoad) {
                if (answer == kYes) loadNamed();
                else openLoadSave();
                break;
            }
            if (answer == kYes) {
                openScreen(Screen::LoadSave);
                saveNamed();
            } else {
                openLoadSave();
            }
            break;
        default:
            break;
    }
}

// One frame of a question: its three buttons.
void Engine::tickQuery(bool released) {
    const BootData::QueryDialog& d = boot_.query[queryDialog(queryFor_)];
    for (int b = 0; b < 3; ++b) {
        const Rect& place = d.place[size_t(b)];
        // The original takes the pointer a little outside a button: 20 pixels to the right and
        // below, 10 above.
        const bool over = pointerX_ >= place.left && pointerX_ < place.right + 20 && pointerY_ >= place.top - 10 &&
                          pointerY_ < place.bottom + 20;
        if (!over) continue;
        pointerOver_ = true;
        if (screenPicture_) {
            blit(screen_, place.left, place.top, *screenPicture_, d.lit[size_t(b)], screen_.bounds());
        }
        if (released) {
            answerQuery(b);
            return;
        }
    }
}

// One frame of the Load & Save screen.
void Engine::tickLoadSave(uint32_t deltaMs, bool released) {
    if (boot_.loadSave.slots) {
        tickSlotSave(deltaMs, released);
        return;
    }
    const BootData::LoadSaveScreen& s = boot_.loadSave;
    enum { kSave, kUp, kDown, kLoad, kCancel };
    if (has(Feature::screenButtonPress) && buttonPress_.button >= 0) released = false;  // (see below)
    const std::shared_ptr<const Surface> buttons = resources_.has(s.buttonsImage) ? resources_.image(s.buttonsImage) : nullptr;
    const bool asBefore = savedNoticeMs_ > 0 && has(Feature::savedNoticeAsBefore);
    std::vector<std::string> names = asBefore ? namesAtSave_ : savedNames();
    if (names.size() > kMostListed) names.resize(kMostListed);
    const size_t font = std::min<size_t>(s.font, fonts_.count() ? fonts_.count() - 1 : 0);

    // The list is turned a page at a time. The first page has the row a name is typed in and one
    // row fewer for saved games; the pages after it have their own background and use every row.
    const size_t firstRows = s.row.size() - 1;
    const size_t pages = names.size() <= firstRows ? 1 : 1 + (names.size() - firstRows + s.row.size() - 1) / s.row.size();
    savePage_ = std::min(savePage_, pages - 1);
    const bool firstPage = savePage_ == 0;
    if (!firstPage && resources_.has(s.nextPagesImage)) {
        const std::shared_ptr<const Surface> pagesImage = resources_.image(s.nextPagesImage);
        blit(screen_, 0, 0, *pagesImage, screen_.bounds(), screen_.bounds());
    }

    // The name is typed on the keyboard. It is asked for once the name's row has been clicked, and
    // let go by a click anywhere else, so that an on-screen keyboard does not cover the list.
    const bool overName = firstPage && s.nameRow.contains(pointerX_, pointerY_);
    if (released) saveTyping_ = overName;
    pointerOver_ = pointerOver_ || overName;
    keyboardWanted_ = saveTyping_;
    typingArea_ = s.nameRow;
    if (saveTyping_) typingChars_ = fonts_.writable(std::min<size_t>(s.typingFont, fonts_.count() ? fonts_.count() - 1 : 0));
    bool entered = false;
    while (!keys_.empty()) {
        const uint8_t c = keys_.front();
        keys_.pop_front();
        if (c == 13) {
            // Enter ends the typing; with a saved game picked and nothing being typed, it loads.
            if (saveTyping_) saveTyping_ = false;
            else entered = true;
        } else if (!saveTyping_) {
            continue;
        } else if (c == 8) {
            if (!saveName_.empty()) saveName_.pop_back();
        } else if (c >= 32 && typingChars_.find(char(c)) != std::string::npos && saveName_.size() < kLongestName) {
            saveName_.push_back(char(c));
        }
    }

    // While "game saved" shows nothing answers; the list is drawn under it, the new game's name in it (game 12
    // to 15: the list as it was before the save).
    if (savedNoticeMs_ > 0) released = false;

    if (savedNoticeMs_ > 0) {
        entered = false;
        saveTyping_ = false;
    }
    const bool isListed = std::find(names.begin(), names.end(), saveName_) != names.end();
    const bool can[5] = {gameUnderWay_ && !saveName_.empty(), savePage_ > 0, savePage_ + 1 < pages, isListed, true};
    // As in the original, a button that cannot be used is shown switched off, except these, which
    // are not there at all: a page arrow with no page to turn to, and Save on the pages after the first.
    const bool absent[5] = {!firstPage, !can[kUp], !can[kDown], false, false};
    int clicked = entered && isListed ? int(kLoad) : -1;
    // (Games 3 to 15: a button let go
    // on shows its pressed look, plays channel 23's sound and acts once the summary's press time is over and that sound
    // has ended; meanwhile nothing else answers.)
    const bool pressShown = has(Feature::screenButtonPress);
    const bool pressing = pressShown && buttonPress_.button >= 0;
    if (pressing) {
        released = false;
        clicked = -1;
    }
    for (int b = 0; b < 5; ++b) {
        if (absent[b]) continue;
        const auto& button = s.button[size_t(b)];
        const bool over = !pressing && can[b] && button.place.contains(pointerX_, pointerY_);
        pointerOver_ = pointerOver_ || over;
        int look = !can[b] ? 3 : over && pointerDown_ ? 1 : over ? 2 : 0;
        if (pressing && buttonPress_.button == b) look = 1;
        if (buttons) blit(screen_, button.place.left, button.place.top, *buttons, button.look[size_t(look)], screen_.bounds());
        if (over && released) {
            if (pressShown) {
                buttonPress_ = ButtonPress{b, Rect{}, button.place, boot_.pressMs, kPressChannel};
                playSlotSound(23);
            } else {
                clicked = b;
            }
        }
    }
    if (pressing) {
        const int pressed = buttonPress_.button;
        if (buttonPressOver(deltaMs)) clicked = pressed;
    }
    // As in the original, a name stands on a line a little above its row's bottom edge.
    const auto footed = [&](size_t f, const Rect& row) { return row.bottom + s.textY - fonts_.letterHeight(f); };
    const size_t firstRow = firstPage ? 1 : 0;
    const size_t firstName = firstPage ? 0 : firstRows + (savePage_ - 1) * s.row.size();
    for (size_t r = firstRow; r < s.row.size() && firstName + (r - firstRow) < names.size(); ++r) {
        const std::string& name = names[firstName + (r - firstRow)];
        // As in the original, the saved game picked and the one under the pointer are written in the
        // screen's second font.
        const size_t second = std::min<size_t>(s.typingFont, fonts_.count() ? fonts_.count() - 1 : 0);
        const size_t rowFont = name == saveName_ || s.row[r].contains(pointerX_, pointerY_) ? second : font;
        fonts_.draw(screen_, rowFont, s.row[r].left + s.textX, footed(rowFont, s.row[r]), name, screen_.bounds());
        if (!s.row[r].contains(pointerX_, pointerY_)) continue;
        pointerOver_ = true;
        if (released) saveName_ = name;  // a click on a saved game takes its name
    }
    if (firstPage) {
        // The name being typed is in the screen's second font, with a mark after it that comes and goes.
        const size_t typing = std::min<size_t>(s.typingFont, fonts_.count() ? fonts_.count() - 1 : 0);
        saveBlinkMs_ = saveTyping_ ? saveBlinkMs_ + deltaMs : 0;
        const bool mark = saveTyping_ && (saveBlinkMs_ / s.blinkMs) % 2 == 0;
        fonts_.draw(screen_, typing, s.nameRow.left + s.textX, footed(typing, s.nameRow), saveName_, screen_.bounds());
        // The mark is a small piece of the typing font's picture, set after the name with its foot on the name's.
        if (mark) {
            fonts_.drawPiece(screen_, typing, s.typingMark, s.nameRow.left + s.textX + fonts_.width(typing, saveName_),
                             s.nameRow.bottom + s.textY - s.typingMark.height(), screen_.bounds());
        }
    }

    if (savedNoticeMs_ > 0) {
        // (Games 13 to 15: through the two seconds after a save the screen's stage sets the
        // empty shape, 24 in games 13 and 14 and 23 in game 15, unlit, and nothing else;
        // the buttons' hover is not run.)
        if (has(Feature::noticeEmptyPointer)) {
            pointerKind_ = has(Feature::noticePointer23) ? 23 : 24;
            pointerOver_ = false;
        }
        // "Game saved": shown for two seconds, then back to the game.
        if (resources_.has(s.savedImage)) {
            const std::shared_ptr<const Surface> notice = resources_.image(s.savedImage);
            // (Games 13 to 15: the notice's rectangle is the one in its picture's own
            // header, centered as half the screen's size plus one less half the rectangle's, each half cut toward
            // zero. That rectangle's right and bottom are the picture's last column and row (in the games' data),
            // so its halves are of the width and height less one.)
            int32_t x = (screen_.width - notice->width) / 2, y = (screen_.height - notice->height) / 2;
            if (has(Feature::noticeEmptyPointer)) {
                x = (screen_.width + 1) / 2 - (notice->width - 1) / 2;
                y = (screen_.height + 1) / 2 - (notice->height - 1) / 2;
            }
            // (Game 12: the notice is not centered; its header's rectangle is copied
            // to the screen's top-left corner. That rectangle starts at (0, 0) in game 12's data.)
            if (has(Feature::noticeAtCorner)) x = y = 0;
            blit(screen_, x, y, *notice, notice->bounds(), screen_.bounds());
        }
        savedNoticeMs_ = savedNoticeMs_ > deltaMs ? savedNoticeMs_ - deltaMs : 0;
        if (savedNoticeMs_ == 0) {
            // As in the original, saving goes back to the game that was saved, not to the menu. (Games 12 to 15:
            // back to the state the screen was opened from, which the menu's Load & Save
            // leaves as it was on entering the menu: the game, when the menu was opened from one; else the start-up,
            // which at once sets the main menu again. Games 12 to 15: then,
            // when the button last pressed was Save and a game has been started or loaded, to the game instead. A
            // save needs a game under way (Save is switched off without one), so after the notice it is always the
            // game here: `gameUnderWay_` is that started word.)
            keyboardWanted_ = false;
            if (gameUnderWay_) closeScreen();
            else openScreen(Screen::Menu);
        }
        return;
    }

    switch (clicked) {
        case kSave:
            // A name already used is asked about before its game is replaced.
            if (isListed) askQuery(kAskReplace);
            else saveNamed();
            break;
        case kUp:
            --savePage_;
            break;
        case kDown:
            ++savePage_;
            break;
        case kLoad:
            // So is a game in play that has not been saved.
            if (unsaved_ && gameUnderWay_) askQuery(kAskLoad);
            else loadNamed();
            break;
        case kCancel:
            keyboardWanted_ = false;
            openScreen(Screen::Menu);
            break;
        default:
            break;
    }
}

void Engine::keepSecondChance() {
    secondChance_ = save();
    saves_->write(kSecondChanceName, secondChance_);  // so that it outlasts this run
    log("second chance: kept");
}

void Engine::saveNamed(const std::string& name) {
    saves_->write(std::string(kNamedSavePrefix) + name, save());
    log("kept as " + name);
}

void Engine::loadNamed(const std::string& name) {
    Bytes kept;
    if (!saves_->read(std::string(kNamedSavePrefix) + name, kept)) {
        log("nothing kept as " + name);
        return;
    }
    loadNamed_ = name;  // (taken at the next tick: the record that asks for it is still running)
}

// ── the slot screen (games 1 and 2) ───────────────────────────────────

// (Games 1 and 2: each slot is a file of its own, "<the slots' file name><its
// number>", holding the game and the name typed for it. Krolmeister keeps the game under that name in its store and
// the slot's name beside it, under the same name hidden.)
void Engine::readSlotNames() {
    const BootData::LoadSaveScreen& s = boot_.loadSave;
    for (size_t i = 0; i < slotNames_.size(); ++i) {
        const std::string key = s.slotFile + std::to_string(i);
        Bytes data;
        slotUsed_[i] = saves_->read(key, data);
        Bytes name;
        slotNames_[i] = slotUsed_[i] && saves_->read(std::string(1, kSecondChanceName[0]) + key, name)
                            ? std::string(name.begin(), name.end())
                            : slotUsed_[i] ? std::string() : s.emptyName;
    }
}

// A button's sound: the boot's sound loaded on that channel, played on the screens' own channel. (Games 3 to 15: the
// boot's sound descriptions are of 49 bytes, the name 33, the channel, then the loops at 41 and the volume at 45.)
void Engine::playSlotSound(int channel) {
    if (channel < 20 || channel > 24) return;
    const Bytes& d = boot_.loadSave.slotSounds[size_t(channel - 20)];
    if (recordUnits_.smallSizes()) {
        playChunkSound(*this, d, 20, 26, kPressChannel);
        return;
    }
    if (d.size() < 47) return;
    In in(d);
    const std::string name = in.name(33);
    in.seek(41);
    const uint32_t loops = in.u32();
    playSound(name, kPressChannel, loops, in.u16());
}

bool Engine::buttonPressOver(uint32_t deltaMs) {
    buttonPress_.leftMs = buttonPress_.leftMs > deltaMs ? buttonPress_.leftMs - deltaMs : 0;
    if (buttonPress_.leftMs > 0 || (buttonPress_.channel >= 0 && mixer_.playing(buttonPress_.channel))) return false;
    buttonPress_.button = -1;
    return true;
}

// (Games 1 and 2, while a slot's name is typed: Home and End put the typing at
// the name's start and end, Left and Right move it a letter (not past the name's end, nor the 22nd letter).)
bool Engine::slotTypingKey(int code) {
    if (!boot_.loadSave.slots || screen_now_ != Screen::LoadSave || slotTyping_ < 0) return false;
    const std::string& name = slotNames_[size_t(slotTyping_)];
    if (code == 36) slotCursor_ = 0;
    else if (code == 35) slotCursor_ = name.size();
    else if (code == 37 && slotCursor_ > 0) --slotCursor_;
    else if (code == 39 && slotCursor_ < boot_.loadSave.nameLength && slotCursor_ < name.size()) ++slotCursor_;
    else return code >= 35 && code <= 39 && code != 38;
    return true;
}

// One frame of the slot screen. A click on a button shows its pressed look and
// plays a sound: a save button's on channel 22, or 23 with no game under way; a load button's on 22, or 23 for an
// empty slot; a row's on 24, or 23 with no game under way; Done's on 24. (Game 2 switches off the buttons that would
// play 23, showing them so, and they take no click; it plays 22 for save and load buttons, 24 for rows and Done.)
// When the press time is over and the sound has ended the button acts: a save button keeps the game in its slot under
// the slot's name, if a game is under way; a load button loads its slot's game, if there is one; a row, with a game
// under way, empties its name and takes the typing; Done goes back to the menu. While a name is typed only that slot's
// save button and its Cancel (in its load button's place) take a click, each playing 22: save keeps the game with the
// new name, Cancel puts the names back as they are kept. Game 2 shows a button under the pointer lit and a row under
// it in its second font, rows switched off in its third, and the row being typed in its second.
void Engine::tickSlotSave(uint32_t deltaMs, bool released) {
    const BootData::LoadSaveScreen& s = boot_.loadSave;
    const bool first = has(Feature::slotScreenWithoutLitLooks);
    const bool typing = slotTyping_ >= 0;
    const size_t slot = typing ? size_t(slotTyping_) : 0;
    constexpr int kDone = 21, kCancel = 22;
    const size_t kSlotNameLength = s.nameLength;
    const auto fontOf = [&](uint16_t f) { return std::min<size_t>(f, fonts_.count() ? fonts_.count() - 1 : 0); };

    // (In both games: the letters taken are A to Z either case, 0 to 9, the space and . , = : - ?)
    keyboardWanted_ = typing;
    if (typing) {
        typingArea_ = s.slotPlace[14 + slot];
        typingChars_.clear();
        for (int c = 32; c < 127; ++c) {
            if (std::isalnum(c) || std::strchr(" .,=:-?", c)) typingChars_.push_back(char(c));
        }
    }
    // (Games 3 to 7: while the notice shows after a save, nothing answers.)
    const bool notice = savedNoticeMs_ > 0;
    if (notice) released = false;
    bool entered = false;
    while (!keys_.empty()) {
        const uint8_t c = keys_.front();
        keys_.pop_front();
        if (!typing || notice) continue;
        std::string& name = slotNames_[slot];
        // (Game 7: Enter, with a name typed, is the typed slot's save button, acting at once.)
        if (c == 13 && s.enterSaves && !name.empty()) entered = true;
        if (c == 8) {
            if (slotCursor_ > 0 && slotCursor_ <= kSlotNameLength && !name.empty()) name.erase(--slotCursor_, 1);
        } else if (c >= 32 && slotCursor_ < kSlotNameLength && name.size() < kSlotNameLength &&
                   typingChars_.find(char(c)) != std::string::npos) {
            name.insert(slotCursor_++, 1, char(c));
        }
    }

    // Which buttons take a click now (game 2 shows the others switched off; game 1 takes every click).
    const auto live = [&](int b) {
        if (typing) return b == int(slot) || b == kCancel;
        if (first) return b <= kDone;
        if (b < 7 || (b >= 14 && b < kDone)) return gameUnderWay_;
        if (b < 14) return slotUsed_[size_t(b - 7)];
        return b == kDone;
    };
    const auto placeOf = [&](int b) { return b == kCancel ? s.cancelPlace[slot] : s.slotPlace[size_t(b)]; };
    int over = -1;
    if (buttonPress_.button < 0 && !notice) {
        for (int b = 0; b <= kCancel && over < 0; ++b) {
            if (live(b) && placeOf(b).contains(pointerX_, pointerY_)) over = b;  // (Cancel lives only while typing)
        }
    }
    pointerOver_ = pointerOver_ || over >= 0;
    const auto draw = [&](const Rect& look, const Rect& place) {
        if (screenPicture_ && !look.empty()) blit(screen_, place.left, place.top, *screenPicture_, look, screen_.bounds());
    };
    if (!first) {
        for (int b = 0; b <= kDone; ++b) {
            if ((b < 14 || b == kDone) && !live(b) && !(typing && b == int(slot) + 7)) draw(s.slotOff[size_t(b)], s.slotPlace[size_t(b)]);
        }
        if (over >= 0 && over != kCancel && (over < 14 || over == kDone)) draw(s.slotLit[size_t(over)], s.slotPlace[size_t(over)]);
    }
    if (typing) draw(over == kCancel && !first ? s.cancelLit : s.cancelLook[slot], s.cancelPlace[slot]);

    // The names, each where its row is; the one being typed with the typing mark after the letters before the typing,
    // coming and going.
    for (size_t i = 0; i < slotNames_.size(); ++i) {
        const Rect& row = s.slotPlace[14 + i];
        uint16_t f = s.font;
        if (!first) {
            if (typing) f = i == slot ? s.litFont : s.offFont;
            else if (!live(int(14 + i))) f = s.offFont;
            else if (over == int(14 + i)) f = s.litFont;
        }
        const size_t font = fontOf(f);
        fonts_.draw(screen_, font, row.left + s.textX, row.bottom + s.textY - fonts_.letterHeight(font), slotNames_[i], screen_.bounds());
        if (!typing || i != slot) continue;
        saveBlinkMs_ += deltaMs;
        if (!s.blinks || (saveBlinkMs_ / s.blinkMs) % 2 == 0) {
            const int32_t before = fonts_.width(font, slotNames_[i].substr(0, slotCursor_));
            fonts_.drawPiece(screen_, font, s.typingMark, row.left + std::max(0, before - 2), row.bottom - s.typingMark.height(),
                             screen_.bounds());
        }
    }

    // (Games 3 to 7: the notice picture's part, copied plain, centered in
    // the screen's part shown: each half of the two widths (and heights) cut toward zero, the notice's taken from the
    // shown part's; then, its two seconds over, the screen is set again.)
    if (notice) {
        if (resources_.has(s.savedImage)) {
            const std::shared_ptr<const Surface> picture = resources_.image(s.savedImage, false);
            const Rect& r = s.savedSource;
            blit(screen_, s.source.width() / 2 - r.width() / 2, s.source.height() / 2 - r.height() / 2, *picture, r,
                 screen_.bounds());
        }
        savedNoticeMs_ = savedNoticeMs_ > deltaMs ? savedNoticeMs_ - deltaMs : 0;
        if (savedNoticeMs_ == 0) readSlotNames();
        return;
    }
    if (entered && buttonPress_.button < 0) {
        slotAct(int(slot));
        return;
    }

    if (buttonPress_.button < 0) {
        if (over < 0 || !released) return;
        int channel = 24;
        if (s.slotsWithNotice) channel = typing || over < 14 ? 20 : 23;  // (games 3 to 7)
        else if (typing) channel = 22;
        else if (over < 7) channel = first && !gameUnderWay_ ? 23 : 22;
        else if (over < 14) channel = first && !slotUsed_[size_t(over - 7)] ? 23 : 22;
        else if (over < kDone) channel = first && !gameUnderWay_ ? 23 : 24;
        buttonPress_ = ButtonPress{over, over == kCancel ? s.cancelDown : s.slotDown[size_t(over)], placeOf(over), boot_.pressMs, kPressChannel};
        playSlotSound(channel);
    }
    // (Game V01: the pressed look is copied keyed, its rectangle as it stands, without its
    // right column and bottom row.)
    if (pressSheet_ && buttonPress_.look.width() > 1 && buttonPress_.look.height() > 1) {
        const Rect& look = buttonPress_.look;
        blit(screen_, buttonPress_.place.left, buttonPress_.place.top, *pressSheet_,
             Rect{look.left, look.top, look.right - 1, look.bottom - 1}, screen_.bounds());
    } else {
        draw(buttonPress_.look, buttonPress_.place);
    }
    const int pressed = buttonPress_.button;
    if (!buttonPressOver(deltaMs)) return;
    slotAct(pressed);
}

// A slot screen's button acting, its press over. False when a question was asked first (games 6 and 7).
// (Games 6 and 7: a save button asks before replacing, once, unless the slot holds no game
// (shows the empty slot's name), or the name it goes by holds none; out of typing it also goes on unasked when the game
// has nothing unsaved and the slot's name is the one it goes by. Asking, that name becomes the slot's. A load button
// asks once, when the game in play has something unsaved. Typing begins with the name it goes by set to the slot's.
// Game 7: a slot saved under the empty slot's name is saved under the chunk's other name and the slot's number.)
bool Engine::slotAct(int pressed) {
    const BootData::LoadSaveScreen& s = boot_.loadSave;
    constexpr int kDone = 21;
    const bool typing = slotTyping_ >= 0;
    if (pressed == kDone) {
        keyboardWanted_ = false;
        openScreen(Screen::Menu);
        return true;
    }
    if (pressed >= 7 && pressed < 14 && !typing) {
        if (s.slotAsks && !slotAskedLoad_ && unsaved_ && gameUnderWay_) {
            slotAskedLoad_ = true;
            slotPending_ = pressed;
            askQuery(kAskLoad);
            return false;
        }
        if (!slotUsed_[size_t(pressed - 7)]) return true;
        saveName_ = s.slotFile + std::to_string(pressed - 7);
        loadNamed();
        return true;
    }
    if (pressed >= 14 && pressed < kDone && !typing) {
        if (!gameUnderWay_) return true;
        slotTyping_ = pressed - 14;
        if (s.slotAsks) slotKnownName_ = slotNames_[size_t(slotTyping_)];
        slotNames_[size_t(slotTyping_)].clear();
        slotCursor_ = 0;
        saveBlinkMs_ = 0;
        return true;
    }
    bool noticed = false;
    if (pressed < 7 && gameUnderWay_) {
        const std::string key = s.slotFile + std::to_string(pressed);
        std::string name = slotNames_[size_t(pressed)];
        if (s.slotAsks && !slotAskedSave_ && name != s.emptyName && slotKnownName_ != s.emptyName &&
            (typing || unsaved_ || name != slotKnownName_) && (!typing || name != slotKnownName_)) {
            slotAskedSave_ = true;
            slotKnownName_ = name;
            slotPending_ = pressed;
            askQuery(kAskReplace);
            return false;
        }
        slotAskedSave_ = false;
        if (!s.unnamedName.empty() && name == s.emptyName) name = s.unnamedName + std::to_string(pressed);
        for (const std::unique_ptr<Record>& r : records_) {
            if (r->active && !r->done) r->beforeSave(*this);
        }
        if (writeSave(key)) {
            saves_->write(std::string(1, kSecondChanceName[0]) + key, Bytes(name.begin(), name.end()));
            unsaved_ = false;
            noticed = s.slotsWithNotice;
        }
    }
    // A save, a Cancel, and a click that did nothing all leave the typing and read the names again (games 3 to 7: after
    // a save, once the notice has shown).
    slotTyping_ = -1;
    keyboardWanted_ = false;
    if (noticed) savedNoticeMs_ = kSavedNoticeMs;
    else readSlotNames();
    return true;
}

}  // namespace krol::game
