// Part of the Krolmeister Project (2019-2026).

// The telephones: keys over a picture of a telephone and the numbers they can call. Each is a general mechanic driven
// entirely by its record (DD-012); what each rests on is said with it.

#include "../../game/leftover.h"
#include "puzzle.h"
#include "zones.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <deque>
#include <map>
#include <set>
#include <tuple>

namespace krol::game {

using namespace detail;

namespace {

constexpr int32_t kPuzzleZ = 100;

constexpr int32_t kHandShape = 18;  // (the hand, as game 13 numbers its pointer shapes)

// A scene change with a flag, as this version's telephone keeps them: the scene, then the change's sound word (in game
// 14, it writes the main-rendering word: see Engine::mainRendering), then the flag (its value in a word of its own).
struct PhoneOutcome {
    SceneChange change;
    Flag flag;

    void read(In& in) {
        change = readSceneChange(in);
        change.soundWord = in.u16();
        flag.label = in.s16();
        flag.value = uint8_t(in.u16());
    }
};

// The outcome part the game's puzzles share: a scene, its frame, a flag and its value.
SceneAndFlag readSceneAndFlag(In& in) {
    SceneAndFlag p;
    readSceneFrameFlag(in, p);
    return p;
}

// The desk telephone: twelve keys over the scene's picture of a telephone, the address book written out while it is
// up, and the numbers it can call. A number is dialed key by key (key N is the digit N; 10 and 11 are the star and the
// hash); once it has as many digits as a number has, or matches the start of a number that ends there, the line rings.
// A number that answers plays its call, with its words, and then goes on to its scene and sets its flag (the scene
// shown now if it names none); any other number gets the "dial again" words and sound, and the scene is entered
// afresh. A click on the way out hangs up, with its sound, and goes to the exit scene.
// (The original also writes a "ringing" line while it rings, from text of its own that the package does not carry, so
// nothing is written then.)
// The earlier form (`telephone/title-strings`, games 3 to 7, and `telephone/map-screen`, games 1 and 2 in their
// units): no length words; a number is long distance
// (11 digits) when its first digit is 1, else local: 7 digits, or in games 3 to 7 fewer where a number of the list
// matching the digits so far ends with 10 right after them; it rings once that many are in, with the original's
// "ringing" words (captions on), and only then is the first number whose first digits equal the dialed ones chosen; the
// words of a call and of "dial again" only with captions on; a scene of 9999 changes nothing; the parts show the hand
// (game 1's plain hotspot pointer) whatever the line is doing.
class Telephone : public Puzzle {
public:
    Telephone() = default;
    explicit Telephone(bool fixedLengths, bool unsoundedEndsAtOnce = false)
        : fixedLengths_(fixedLengths), unsoundedEndsAtOnce_(unsoundedEndsAtOnce) {}
    void readWith(In& in, Engine& e) override {
        plainPointers_ = e.has(Feature::telephonePlainPointers);
        read(in);
    }
    void read(In& in) override {
        smallUnits_ = in.units.smallSizes();
        image_ = in.name();
        for (Rect& r : keyArt_) r = in.rect();
        for (Rect& r : keySpot_) r = in.rect();
        talk_.readNormal(in);
        key_.readNormal(in);
        ring_.readNormal(in);
        tone_.readNormal(in);
        again_.readNormal(in);
        hangUp_.readNormal(in);
        for (std::string& name : keySounds_) name = in.name();
        book_ = in.pieces(200);
        againText_ = in.pieces(200);
        reload_.read(in);
        exit_.read(in);
        exitSpot_ = in.rect();
        if (!fixedLengths_) {
            length_ = in.u16();
            longLength_ = in.u16();
        }
        calls_.resize(in.u16());
        for (Call& c : calls_) {
            for (uint8_t& d : c.number) d = in.u8();
            c.sound = in.name();
            c.text = in.pieces(200);
            c.outcome.read(in);
        }
    }
    Rect exitArea() const override { return state == State::Run ? exitSpot_ : Rect{}; }
    // (Game 14: over a key the pointer keeps its kind, the plain one here, lit, whatever the line is doing; over the
    // way out it is 10, not lit.)
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || (!plainPointers_ && !fixedLengths_ && line_ != Line::Waiting)) return -1;
        if (anyContains(keySpot_, x, y)) return fixedLengths_ ? (smallUnits_ ? kCursorHotspot : 1) : plainPointers_ ? kPointerPlain : kHandShape;
        return -1;
    }
    bool partShapeUntranslated() const override { return plainPointers_ && !fixedLengths_; }
    int32_t exitShape() const override { return plainPointers_ ? 10 : 9; }
    bool exitLit() const override { return !plainPointers_; }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run) return false;
        // The way out works whatever the line is doing.
        if (exitSpot_.contains(x, y)) {
            hangUp_.play(e);
            line_ = Line::HangUp;
            return true;
        }
        if (line_ != Line::Waiting) return false;
        for (size_t i = 0; i < keySpot_.size(); ++i) {
            if (!keySpot_[i].contains(x, y)) continue;
            press(e, i);
            return true;
        }
        return false;
    }
    void execute(Engine& e) override {
        if (state == State::Begin) {
            tone_.play(e);
            say(e, book_, false);
            dialed_.clear();
            line_ = Line::Waiting;
            pressed_ = -1;
            selected_ = -1;
            state = State::Run;
        }
        if (state == State::Trigger) {
            end(e);
            return;
        }
        switch (line_) {
            case Line::Waiting:
                if (check_) dialing(e);
                break;
            case Line::KeyDown:
                if (!e.soundPlaying(key_.channel)) {
                    pressed_ = -1;
                    line_ = Line::Waiting;
                }
                break;
            case Line::Ringing:
                if (e.soundPlaying(ring_.channel)) break;
                e.stopSound(ring_.channel);
                if (selected_ >= 0) {
                    const Call& call = calls_[size_t(selected_)];
                    say(e, call.text, true);
                    SoundRef said = talk_;
                    said.name = call.sound;
                    said.play(e);
                    line_ = Line::Call;
                } else {
                    if (fixedLengths_) say(e, againText_, true); else e.showCaption(againText_, true);
                    dialed_.clear();
                    again_.play(e);
                    line_ = Line::BadNumber;
                }
                break;
            case Line::Call:
                if (!e.soundPlaying(talk_.channel)) state = State::Trigger;
                break;
            case Line::BadNumber:
                if (unsounded(again_) || !e.soundPlaying(again_.channel)) state = State::Trigger;
                break;
            case Line::HangUp:
                // (Games 3 to 7: a hang-up or "dial again" whose sound is "NO SOUND" ends the telephone at once; only one
                // that plays a sound waits for its channel, which the dial tone may still hold otherwise.)
                if (unsounded(hangUp_) || !e.soundPlaying(hangUp_.channel)) state = State::Trigger;
                break;
        }
        if (state == State::Trigger) {
            end(e);
            return;
        }
        if (pressed_ >= 0 && e.drawing() && e.resources().has(image_)) {
            if (!picture_) picture_ = e.resources().image(image_);
            const Rect& dest = keySpot_[size_t(pressed_)];
            e.draw({kPuzzleZ, picture_, keyArt_[size_t(pressed_)], dest.left, dest.top});
        }
    }

private:
    enum class Line { Waiting, KeyDown, Ringing, Call, BadNumber, HangUp };
    static constexpr uint8_t kStar = 10;
    static constexpr size_t kMostDigits = 11;
    struct Call {
        std::array<uint8_t, kMostDigits> number{};
        std::string sound, text;
        PhoneOutcome outcome;
    };

    // The telephone's words: its address book always, the others with captions on only. (Games 1 and 2: written on the
    // text box by its other records' writer, see Engine::writeFramePlainText.)
    void say(Engine& e, const std::string& words, bool captioned) {
        if (smallUnits_ && (!captioned || e.closedCaptions()) && e.writeFramePlainText(words)) return;
        if (captioned) e.showSpoken(words); else e.showCaption(words, true);
    }
    void press(Engine& e, size_t key) {
        e.stopSound(tone_.channel);
        dialed_.push_back(uint8_t(key));
        check_ = true;
        if (dialed_.size() > kMostDigits) {
            dialed_.clear();
            check_ = false;
        }
        SoundRef click = key_;
        click.name = keySounds_[key];
        pressed_ = int(key);
        // (A key with no sound does not hold the keypad up.)
        if (click.name.empty() || click.name == "NO SOUND") {
            line_ = Line::Waiting;
            return;
        }
        click.play(e);
        line_ = Line::KeyDown;
    }
    // Whether what has been dialed is a number to call, or long enough to ring as one that is not.
    void dialing(Engine& e) {
        check_ = false;
        if (fixedLengths_) {
            const bool longDistance = !dialed_.empty() && dialed_[0] == 1;
            size_t wanted = longDistance ? kMostDigits : 7;
            // (Games 3 to 7: a local number of the list that matches the digits so far and ends with 10 right after
            // them sets the length.)
            for (size_t i = 0; !longDistance && !smallUnits_ && i < calls_.size() && wanted == 7; ++i) {
                for (size_t p = 0; p < 7 && p < dialed_.size(); ++p) {
                    if (calls_[i].number[p] != dialed_[p]) break;
                    if (calls_[i].number[p + 1] == kStar) {
                        wanted = p + 1;
                        break;
                    }
                }
            }
            if (dialed_.size() < wanted) return;
            selected_ = -1;
            for (size_t i = 0; i < calls_.size() && selected_ < 0; ++i) {
                if (std::equal(dialed_.begin(), dialed_.begin() + std::ptrdiff_t(wanted), calls_[i].number.begin())) selected_ = int(i);
            }
            const std::string ringing = e.placedText("telephone", "ringing");
            if (!ringing.empty()) say(e, ringing, true);
            if (!silentName(ring_.name)) ring_.play(e);
            line_ = Line::Ringing;
            return;
        }
        const size_t wanted = !dialed_.empty() && dialed_[0] == 1 ? longLength_ : length_;
        const bool complete = dialed_.size() >= wanted;
        selected_ = -1;
        for (size_t i = 0; i < calls_.size() && selected_ < 0; ++i) {
            const Call& c = calls_[i];
            bool matches = dialed_.size() <= kMostDigits;
            for (size_t j = 0; matches && j < dialed_.size(); ++j) matches = dialed_[j] == c.number[j];
            // A shorter number ends with a star after its last digit.
            if (matches && !complete) matches = dialed_.size() < kMostDigits && c.number[dialed_.size()] == kStar;
            if (matches) selected_ = int(i);
        }
        if (selected_ < 0 && !complete) return;
        if (!silentName(ring_.name)) ring_.play(e);
        line_ = Line::Ringing;
    }
    void end(Engine& e) {
        for (const SoundRef* s : {&hangUp_, &talk_, &key_, &again_, &ring_, &tone_}) {
            // (Games 1 to 7: a hang-up stops only its own sound once it has been heard; the call's sound, the dial tone
            // or whatever else plays goes on.)
            if (fixedLengths_ && line_ == Line::HangUp && s != &hangUp_) continue;
            e.stopSound(s->channel);
        }
        e.showCaption("");
        if (line_ == Line::BadNumber) {
            // The scene is entered again, and the telephone with it.
            e.changeScene(reload_.change);
            e.setFlag(reload_.flag);
        } else if (line_ == Line::Call && selected_ >= 0) {
            PhoneOutcome to = calls_[size_t(selected_)].outcome;
            if (to.change.scene == kNoScene && !fixedLengths_) {
                const int32_t word = to.change.soundWord;
                to.change = e.currentScene();
                to.change.soundWord = word;
            }
            e.changeScene(to.change);
            e.setFlag(to.flag);
        } else if (line_ == Line::HangUp) {
            e.changeScene(exit_.change);
            e.setFlag(exit_.flag);
        }
        finish();
    }

    std::string image_;
    std::array<Rect, 12> keyArt_{}, keySpot_{};
    SoundRef talk_, key_, ring_, tone_, again_, hangUp_;
    std::array<std::string, 12> keySounds_;
    std::string book_, againText_;
    PhoneOutcome reload_, exit_;
    Rect exitSpot_;
    uint16_t length_ = 11, longLength_ = 11;
    bool plainPointers_ = false;
    bool fixedLengths_ = false, smallUnits_ = false;
    bool unsoundedEndsAtOnce_ = false;  // (games 3 to 7, see Line::HangUp)
    bool unsounded(const SoundRef& s) const { return unsoundedEndsAtOnce_ && s.name == "NO SOUND"; }
    std::vector<Call> calls_;
    std::vector<uint8_t> dialed_;
    Line line_ = Line::Waiting;
    bool check_ = false;
    int pressed_ = -1, selected_ = -1;
    std::shared_ptr<const Surface> picture_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/telephone.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
#endif
};

// The telephone (type 116), as in the original: the numbers that can be called (written with dashes and the
// like, of which only the digits, the star and the hash count), each with a flag that must hold (-1: none) and where
// it leads; twelve keys, each with its place in the keys' picture, its place on the screen and its sound; and rules
// for numbers that are not listed, each a beginning and how many more digits may follow it (least and most), with
// where it leads. A key adds its character to the number dialed, plays its sound and is shown pressed for a moment;
// then the phone waits for the next key: the record's long wait, or its short one once the number fits a rule, or
// none once it has the record's most digits. When the wait runs out, a listed number whose flag holds leads to its
// scene; else the first rule the number fits; else the listed number that is empty. The dial tone plays from the
// start and stops then. Nothing happens while nothing is dialed. The ways out are the shared ones.
// (Game 18's, type 157, the same but for two things: at the most digits it waits as long as a key is shown pressed, not
// a tick; and a way out leaves the dial tone to the scene's records.)
class TimeoutTelephone : public Puzzle {
public:
    explicit TimeoutTelephone(bool keepsToneOnExit = false) : keepsToneOnExit_(keepsToneOnExit) {}
    void read(In& in) override {
        most_ = in.u32();
        longWait_ = ticksOf(in);
        shortWait_ = ticksOf(in);
        numbers_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Number& n : numbers_) {
            n.digits = dialable(in.name());
            n.needed.label = in.s16();
            n.needed.value = in.u8();
            n.to = readSceneAndFlag(in);
        }
        keyShape_ = in.u16();
        image_ = in.name();
        pressedTicks_ = ticksOf(in);
        keys_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Key& k : keys_) {
            k.character = char(in.u8());
            k.art = in.rect();
            k.place = in.rect();
            k.sound.read(in);
        }
        rules_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Rule& r : rules_) {
            r.start = dialable(in.name());
            r.least = in.s32();
            r.most = in.s32();
            r.to = readSceneAndFlag(in);
        }
        tone_.read(in);
        exits_.read(in);
    }
    Rect exitArea() const override { return state == State::Run ? exits_.area() : Rect{}; }
    int32_t exitShape() const override { return exits_.shape(); }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run) return -1;
        for (const Key& k : keys_) {
            if (k.place.contains(x, y)) return keyShape_;
        }
        if (const ExitZone* z = exits_.at(x, y)) return z->shape;
        return -1;
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run) return false;
        for (const Key& k : keys_) {
            if (k.place.contains(x, y)) {
                press(e, k);
                return true;
            }
        }
        for (const ExitZone& z : exits_) {
            if (z.area.contains(x, y)) {
                if (!keepsToneOnExit_) e.stopSound(tone_.channel);
                z.outcome.apply(e);
                finish();
                return true;
            }
        }
        return false;
    }
    void execute(Engine& e) override {
        if (state == State::Begin) {
            if (!image_.empty() && e.resources().has(image_)) picture_ = e.resources().image(image_);
            dialed_.clear();
            waitTicks_ = pressedLeft_ = 0;
            pressed_ = nullptr;
            lastMs_ = e.totalTimeMs();
            tone_.play(e);
            state = State::Run;
        }
        if (state != State::Run) return;
        std::string takes;
        for (const Key& k : keys_) takes.push_back(k.character);
        e.requestKeyboard(Rect{}, takes);
        for (int key = e.takeKey(); key >= 0; key = e.takeKey()) {
            for (const Key& k : keys_) {
                if (k.character == char(key)) press(e, k);
            }
        }
        const uint32_t now = e.totalTimeMs();
        const int32_t ticks = int32_t((now - lastMs_) / kTickMs);
        lastMs_ += uint32_t(ticks) * kTickMs;
        pressedLeft_ = std::max(0, pressedLeft_ - ticks);
        if (waitTicks_ > 0) {
            waitTicks_ = std::max(0, waitTicks_ - ticks);
            if (waitTicks_ == 0) {
                ring(e);
                return;
            }
        }
        if (pressed_ && pressedLeft_ > 0 && picture_) e.draw({e.has(Feature::puzzleLayer10) ? 10 : kPuzzleZ, picture_, pressed_->art, pressed_->place.left, pressed_->place.top});
    }

private:
    static constexpr uint32_t kTickMs = 20;  // (the puzzles' tick, as in the original)
    struct Number {
        std::string digits;
        Flag needed;
        SceneAndFlag to;
    };
    struct Key {
        char character = 0;
        Rect art, place;
        SpokenSoundBlock sound;
    };
    struct Rule {
        std::string start;
        int32_t least = 0, most = 0;
        SceneAndFlag to;
    };
    // A time in the record (seconds, as a 4-byte float) in ticks, truncated as the original converts it.
    static int32_t ticksOf(In& in) {
        const uint32_t bits = in.u32();
        float seconds = 0;
        std::memcpy(&seconds, &bits, 4);
        return int32_t(double(seconds) * 50.0);
    }
    static std::string dialable(const std::string& text) {
        std::string out;
        for (char c : text) {
            if ((c >= '0' && c <= '9') || c == '*' || c == '#') out.push_back(c);
        }
        return out;
    }
    bool fits(const Rule& r) const {
        if (dialed_.rfind(r.start, 0) != 0) return false;
        const int32_t length = int32_t(dialed_.size()), base = int32_t(r.start.size());
        return length >= base + r.least && length <= base + r.most;
    }
    const Rule* firstRule() const {
        for (const Rule& r : rules_) {
            if (fits(r)) return &r;
        }
        return nullptr;
    }
    void press(Engine& e, const Key& k) {
        dialed_.push_back(k.character);
        k.sound.play(e);
        if (int32_t(dialed_.size()) >= int32_t(most_)) waitTicks_ = keepsToneOnExit_ ? std::max<int32_t>(pressedTicks_, 1) : 1;
        else waitTicks_ = firstRule() ? shortWait_ : longWait_;
        pressedLeft_ = pressedTicks_;
        pressed_ = &k;
    }
    void go(Engine& e, const SceneAndFlag& to) {
        e.stopSound(tone_.channel);
        flagThenScene(e, to);
        finish();
    }
    void ring(Engine& e) {
        for (const Number& n : numbers_) {
            if (n.digits == dialed_ && (n.needed.label == kNoFlag || e.flag(n.needed.label, n.needed.value))) return go(e, n.to);
        }
        if (const Rule* r = firstRule()) return go(e, r->to);
        for (const Number& n : numbers_) {
            if (n.digits.empty()) return go(e, n.to);
        }
        KROL_FALLBACK("chunk.phone.timeout_no_match", std::string(dialed_.begin(), dialed_.end()));
        e.stopSound(tone_.channel);
        finish();
    }

    bool keepsToneOnExit_ = false;
    uint32_t most_ = 0;
    int32_t longWait_ = 0, shortWait_ = 0, pressedTicks_ = 0;
    std::vector<Number> numbers_;
    int32_t keyShape_ = 0;
    std::string image_;
    std::vector<Key> keys_;
    std::vector<Rule> rules_;
    SpokenSoundBlock tone_;
    ExitZones exits_;
    std::shared_ptr<const Surface> picture_;
    std::string dialed_;
    int32_t waitTicks_ = 0, pressedLeft_ = 0;
    const Key* pressed_ = nullptr;
    uint32_t lastMs_ = 0;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/telephone.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
#endif
};

// The telephone of games 8 and 9 (`telephone:send-key/index-table`, 2174 bytes and 55 for each entry). A class of
// its own: the desk telephone's (`Telephone`) line differs throughout: a send key, a directory paged by two keys, the
// number drawn on a display in the record's font, a picture running until the first key, and the call chosen by the
// first eleven digits after the ring. A key in its cycle plays its own sound and holds the keys until heard out; the
// first digit clears the number; a twelfth digit clears it again; the directory keys show the first listed entry (its
// flag -1 or set) and then the next or the one before, its number put in the row. Send, with digits or the directory
// up: the ringing sound heard out, then the first entry whose eleven digits are the number (listed or not): the answer
// sound heard out and that entry's outcome; none: the "not in service" sound with its words heard out and the record's
// no-match outcome. The way out ends it at once. Pointers: the hand (1) over a live key, 9 the way out. (Every record
// of games 8 and 9 has its own font and the 11-digit form; the local-number form, where a full local number rings by
// itself, is built as the original has it.)
class SendKeyPhonePuzzle : public Puzzle {
public:
    void read(In& in) override {
        image_ = in.name();
        ownFont_ = in.u8() != 0;
        font_ = in.u16();
        animationImage_ = in.name();
        frameMs_ = in.s32();
        frames_ = std::min<uint16_t>(in.u16(), 10);
        for (Rect& r : frameSource_) r = in.rect();
        display_ = in.rect();
        localNumbers_ = in.u8() != 0;
        keys_ = std::min<uint16_t>(in.u16(), 20);
        for (Rect& r : keyDown_) r = in.rect();
        for (Rect& r : keySpot_) r = in.rect();
        directoryLit_ = in.rect();
        in.skip(16);
        upKey_ = in.u16();
        downKey_ = in.u16();
        sendKey_ = in.u16();
        directoryKey_ = in.u16();
        dialingSource_ = in.rect();
        ring_.readNormal(in);
        tone_.readNormal(in);
        answer_.readNormal(in);
        in.skip(49);  // a sound never played
        key_.readNormal(in);
        for (std::string& n : keySounds_) n = in.name();
        notInService_.readNormal(in);
        notInServiceText_ = in.name(200);
        readOutcome(in, noMatch_);
        readOutcome(in, exit_);
        exitSpot_ = in.rect();
        entries_.resize(in.u16());
        for (Entry& en : entries_) {
            en.listedIf = in.s16();
            for (uint8_t& d : en.digits) d = in.u8();
            en.picture = in.rect();
            readOutcome(in, en.outcome);
        }
    }
    Rect exitArea() const override { return state == State::Run ? exitSpot_ : Rect{}; }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run) return -1;
        for (size_t k = 0; k < keys_; ++k) {
            if (keySpot_[k].contains(x, y) && live(k)) return 1;
        }
        return -1;
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run) return false;
        if (exitSpot_.contains(x, y)) {
            end_ = End::Exit;
            state = State::Trigger;
            return true;
        }
        if (stage_ > Stage::Keys || keyCycle_ != 0) return false;
        for (size_t k = 0; k < keys_; ++k) {
            if (!keySpot_[k].contains(x, y) || !live(k)) continue;
            press(e, k);
            return true;
        }
        return false;
    }
    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            picture_ = e.resources().image(image_);
            animation_ = !animationImage_.empty() && e.resources().has(animationImage_) ? e.resources().image(animationImage_) : nullptr;
            elevenDigits_ = !localNumbers_;
            expected_ = 7;
            dialed_.assign(11, 0);
            count_ = 0;
            directory_ = false;
            shown_ = chosen_ = -1;
            keyCycle_ = 0;
            frame_ = 0;
            nextFrameMs_ = now + uint32_t(std::max(frameMs_, 0));
            end_ = End::None;
            tone_.play(e);
            stage_ = Stage::Tone;
            state = State::Run;
        }
        if (state == State::Run) step(e, now);
        if (state == State::Trigger) {
            for (const SoundRef* s : {&ring_, &tone_, &answer_, &key_, &notInService_}) e.stopSound(s->channel);
            e.showCaption("");
            const Outcome* to = end_ == End::Exit ? &exit_ : end_ == End::NoMatch ? &noMatch_
                                : chosen_ >= 0 ? &entries_[size_t(chosen_)].outcome : nullptr;
            if (to) {
                if (to->change.scene != kNoScene) e.changeScene(to->change);
                if (to->flag.label != kNoFlag) e.setFlag(to->flag);
            }
            finish();
            return;
        }
        draw(e);
    }

private:
    enum class Stage { Tone, Keys, Ringing, Answer, NotInService };
    enum class End { None, Exit, NoMatch, Call };
    static constexpr int32_t kPuzzleZ = 100;
    struct Entry {
        int16_t listedIf = -1;
        std::array<uint8_t, 11> digits{};
        Rect picture;
        Outcome outcome;
    };
    // The phone's outcomes: a scene change, its stop-rendering word, a flag and its value in a word.
    static void readOutcome(In& in, Outcome& o) {
        o.change = readSceneChange(in);
        o.change.rendering = in.u16();
        o.flag.label = in.s16();
        o.flag.value = uint8_t(in.u16());
    }
    // Send is live only with digits in or the directory up; up and down only with more than one entry.
    bool live(size_t k) const {
        if (k == sendKey_) return count_ > 0 || directory_;
        if ((k == upKey_ || k == downKey_) && entries_.size() <= 1) return false;
        return true;
    }
    bool listed(Engine& e, const Entry& en) const { return en.listedIf == kNoFlag || e.flag(en.listedIf, 1); }
    // The next listed entry from `from` (forward or back, round), at most every entry tried; the last tried if none.
    int seek(Engine& e, int from, int way) const {
        const int n = int(entries_.size());
        int at = from;
        for (int tries = 0; tries < n; ++tries) {
            at = ((at + way) % n + n) % n;
            if (listed(e, entries_[size_t(at)])) return at;
        }
        return at;
    }
    void press(Engine& e, size_t k) {
        pressedKey_ = int(k);
        keyCycle_ = 1;
        if (k == sendKey_) {
            directory_ = false;
            stage_ = Stage::Ringing;
            ringStarted_ = false;
            return;
        }
        if (k == upKey_ || k == downKey_ || k == directoryKey_) {
            if (entries_.empty()) return;
            if (!directory_) {
                directory_ = true;
                count_ = 0;
                shown_ = seek(e, -1, 1);
            } else if (k == upKey_) {
                shown_ = seek(e, shown_, 1);
            } else if (k == downKey_) {
                shown_ = seek(e, shown_, -1);
            }
            for (size_t i = 0; i < 11; ++i) dialed_[i] = entries_[size_t(shown_)].digits[i];
            return;
        }
        directory_ = false;
        if (count_ == 0) {
            std::fill(dialed_.begin(), dialed_.end(), uint8_t(0));
            elevenDigits_ = k == 1 || !localNumbers_;
        }
        if (count_ < 11) dialed_[count_] = uint8_t(k);
        ++count_;
    }
    void step(Engine& e, uint32_t now) {
        switch (stage_) {
            case Stage::Tone:
                if (keyCycle_ != 0) {
                    e.stopSound(tone_.channel);
                    stage_ = Stage::Keys;
                } else if (animation_ && frames_ > 0 && now >= nextFrameMs_) {
                    frame_ = uint16_t((frame_ + 1) % frames_);
                    nextFrameMs_ = now + uint32_t(std::max(frameMs_, 0));
                }
                [[fallthrough]];
            case Stage::Keys:
                if (stage_ != Stage::Keys && stage_ != Stage::Tone) break;
                if (keyCycle_ == 1) {
                    SoundRef s = key_;
                    s.name = size_t(pressedKey_) < keySounds_.size() ? keySounds_[size_t(pressedKey_)] : std::string();
                    if (silentName(s.name)) {
                        keyCycle_ = 0;
                    } else {
                        s.play(e);
                        keyCycle_ = 2;
                    }
                } else if (keyCycle_ == 2 && !e.soundPlaying(key_.channel)) {
                    keyCycle_ = 0;
                }
                if (keyCycle_ != 0 || stage_ != Stage::Keys) break;
                if (localNumbers_ && !directory_) {
                    // (The local form: a full number rings by itself; 7 digits, or fewer where an entry ends with 10.)
                    if (!elevenDigits_) {
                        expected_ = 7;
                        for (size_t i = 0; i < entries_.size() && expected_ == 7; ++i) {
                            for (size_t p = 0; p < 7 && p < count_; ++p) {
                                if (entries_[i].digits[p] != dialed_[p]) break;
                                if (p + 1 < 11 && entries_[i].digits[p + 1] == 10) {
                                    expected_ = p + 1;
                                    break;
                                }
                            }
                        }
                    }
                    if ((!elevenDigits_ && count_ >= expected_) || (elevenDigits_ && count_ >= 11)) {
                        stage_ = Stage::Ringing;
                        ringStarted_ = false;
                    }
                } else if (count_ > 11) {
                    count_ = 0;
                    std::fill(dialed_.begin(), dialed_.end(), uint8_t(0));
                }
                break;
            case Stage::Ringing:
                if (!ringStarted_) {
                    ringStarted_ = true;
                    keyCycle_ = 0;
                    // (In game 8: the send key, like every key, plays its own sound when the record names one.)
                    if (size_t(pressedKey_) < keySounds_.size() && !silentName(keySounds_[size_t(pressedKey_)])) {
                        SoundRef s = key_;
                        s.name = keySounds_[size_t(pressedKey_)];
                        s.play(e);
                    }
                    ring_.play(e);
                    break;
                }
                if (e.soundPlaying(ring_.channel)) break;
                {
                    const size_t n = elevenDigits_ ? 11 : expected_;
                    chosen_ = -1;
                    for (size_t i = 0; i < entries_.size() && chosen_ < 0; ++i) {
                        if (std::equal(dialed_.begin(), dialed_.begin() + std::ptrdiff_t(n), entries_[i].digits.begin())) chosen_ = int(i);
                    }
                }
                count_ = 0;
                std::fill(dialed_.begin(), dialed_.end(), uint8_t(0));
                if (chosen_ >= 0) {
                    answer_.play(e);
                    stage_ = Stage::Answer;
                } else {
                    notInService_.play(e);
                    if (!notInServiceText_.empty()) e.showSpoken(notInServiceText_);
                    stage_ = Stage::NotInService;
                }
                break;
            case Stage::Answer:
                if (!e.soundPlaying(answer_.channel)) {
                    end_ = End::Call;
                    state = State::Trigger;
                }
                break;
            case Stage::NotInService:
                if (!e.soundPlaying(notInService_.channel)) {
                    end_ = End::NoMatch;
                    state = State::Trigger;
                }
                break;
        }
    }
    void draw(Engine& e) {
        if (!picture_) return;
        if (stage_ == Stage::Tone && animation_ && frame_ < frameSource_.size()) {
            // (The start picture laid at the display's corner.)
            e.draw({kPuzzleZ, animation_, frameSource_[frame_], display_.left, display_.top});
        } else if (stage_ == Stage::Ringing || stage_ == Stage::Answer || stage_ == Stage::NotInService) {
            if (!dialingSource_.empty()) e.draw({kPuzzleZ, picture_, dialingSource_, display_.left, display_.top});
        } else if (directory_ && shown_ >= 0) {
            e.draw({kPuzzleZ, picture_, entries_[size_t(shown_)].picture, display_.left, display_.top});
        } else if (count_ > 0 && ownFont_) {
            // (The digits written in the record's font, 20 points in from the display's corner.)
            std::string digits;
            for (size_t i = 0; i < count_ && i < 11; ++i) digits.push_back(char('0' + dialed_[i] % 10));
            const Fonts& fonts = e.fonts();
            if (fonts.count() > 0) {
                const size_t font = std::min<size_t>(font_, fonts.count() - 1);
                auto surface = std::make_shared<Surface>(std::max(display_.width(), 1), std::max(display_.height(), 1), 0u);
                fonts.draw(*surface, font, 20, 20, digits, surface->bounds());
                e.draw({kPuzzleZ + 1, surface, surface->bounds(), display_.left, display_.top});
            }
        }
        if (keyCycle_ != 0 && pressedKey_ >= 0) {
            e.draw({kPuzzleZ + 2, picture_, keyDown_[size_t(pressedKey_)], keySpot_[size_t(pressedKey_)].left, keySpot_[size_t(pressedKey_)].top});
        }
        if (directory_ && size_t(directoryKey_) < keys_) {
            e.draw({kPuzzleZ + 2, picture_, directoryLit_, keySpot_[directoryKey_].left, keySpot_[directoryKey_].top});
        }
    }

    std::string image_, animationImage_, notInServiceText_;
    bool ownFont_ = false, localNumbers_ = false;
    uint16_t font_ = 0, frames_ = 0, keys_ = 0, upKey_ = 0, downKey_ = 0, sendKey_ = 0, directoryKey_ = 0;
    int32_t frameMs_ = 0;
    std::array<Rect, 10> frameSource_{};
    Rect display_, directoryLit_, dialingSource_, exitSpot_;
    std::array<Rect, 20> keyDown_{}, keySpot_{};
    SoundRef ring_, tone_, answer_, key_, notInService_;
    std::array<std::string, 20> keySounds_;
    Outcome noMatch_, exit_;
    std::vector<Entry> entries_;

    std::shared_ptr<const Surface> picture_, animation_;
    Stage stage_ = Stage::Tone;
    End end_ = End::None;
    std::vector<uint8_t> dialed_;
    size_t count_ = 0, expected_ = 7;
    bool directory_ = false, elevenDigits_ = true, ringStarted_ = false;
    int shown_ = -1, chosen_ = -1, pressedKey_ = -1, keyCycle_ = 0;
    uint16_t frame_ = 0;
    uint32_t nextFrameMs_ = 0;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/telephone.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
#endif
};

}  // namespace

void detail::addTelephonePuzzles(std::map<std::string, Maker>& to) {
    to.insert({
        {"telephone/standalone-camera", made<Telephone>},
        {"telephone/title-strings", made<Telephone, true, true>},
        {"telephone/map-screen", made<Telephone, true>},
        {"telephone/interface-panels", made<TimeoutTelephone>},
        {"telephone/flat-archive", made<TimeoutTelephone, true>},
        {"telephone:send-key/index-table", made<SendKeyPhonePuzzle>},
    });
}

}  // namespace krol::game

#ifdef KROL_ENGINE_QUERY
#include "../../testaids/puzzles/telephone.inc"
#endif
