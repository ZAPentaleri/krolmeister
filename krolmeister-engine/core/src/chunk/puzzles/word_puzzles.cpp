// Part of the Krolmeister Project (2019-2026).

// The puzzles of words and letters: answers typed into boxes, words found or spelled out letter by letter, letters
// decoded, a typing test and a typed chat. Each is a general mechanic driven entirely by its record (DD-012); what each
// rests on is said with it.

#include "../../game/leftover.h"
#include "../records/records_internal.h"
#include "puzzle.h"
#include "../ndui.h"
#include "zones.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <unordered_set>

namespace krol::game {

using namespace detail;

namespace {

constexpr int32_t kPuzzleZ = 100;

constexpr int kBackspace = 8, kEnter = 13;

// The keys the keyboard hands to a typing place (the password puzzle's later form, the typing quiz): letters, digits,
// Backspace, Enter, the space, the marks listed and the accented letters listed. Any other key never reaches it.
bool keyboardTakes(uint8_t c) {
    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) return true;
    static const std::string others =
        "\x08\x0d .,?!/$()&:;+%=-"
        "\xe0\xe7\xe8\xe9\xea\xeb\xf4\xc0\xe2\xee\xf9\xc4\xe4\xd6\xf6\xdc\xfc\xa1\xbf\xd1\xf1\xc9\xe1\xed\xf3\xfa\xdf";
    return c != 0 && others.find(char(c)) != std::string::npos;
}

constexpr int32_t kPuzzleLayer10Z = 10;  // (the layer some of these puzzles draw at: see Feature::puzzleLayer10)

// Boxes to type answers into, one at a time. A box takes any of its record's answers, whatever the
// case of the letters. Each box has a sound and words for a right answer and for a wrong one; when
// every box is right, the record's own sound plays and its outcome follows.
//
// From the record, and as the original types:
// - The blinking cursor is a character kept at the end of the text itself.
// - A character is taken only while the text is at most 13 long and narrower than the box less 20
//   pixels, and, if the record lists the characters it allows, only if it is one of them.
// - Where the record asks for it, the text is checked after every character: a match is right at
//   once, and once the text is as long as the box's longest answer without matching, it is wrong.
//   Otherwise Enter checks it; Enter in an empty box moves to the next box where the record allows.
// - As the original does: a right answer moves the typing on to the next box before its sound; a wrong
//   answer is heard out in its box, which is then emptied.
// Games 8 and 9 (`quiz:fixed-boxes/index-table`, `quiz/index-table`): the right answers
// are kept for each scene with the box being typed in, while the game runs, and given back when the puzzle comes up
// again (a kept box is right). Game 9 reads the record as the later games do. Game 8's record is a fixed form:
// the font, the blink, the box count, five box rects, five boxes (three answers of 20 and a flag), then one right sound
// and its words, one wrong sound and its words, the solved outcome, the finished sound and its words, the way out's
// outcome and its area; it takes letters, digits and spaces only, up to 15 typed; Enter checks the whole text; its way
// out shows the hand (1), as do the other boxes. In both games, the kept answers lie in the saved
// game; kept with it here.
class QuizPuzzle : public Puzzle {
public:
    explicit QuizPuzzle(int form = 0) : form_(form) {}
    Rect exitArea() const override { return state == State::Run ? exitSpot_ : Rect{}; }
    int32_t exitShape() const override { return form_ == 8 ? 1 : 9; }
    void read(In& in) override { throw Error("quiz read without an engine"); (void)in; }
    void readWith(In& in, Engine& e) override {
        if (form_ == 8) {
            readFixedBoxes(in, e);
            return;
        }
        font_ = in.u16();
        blinkMs_ = std::max<uint16_t>(in.u16(), 1);
        cursor_ = char(in.u8());
        allowed_ = in.name(20);
        solved_.read(in);
        solveSound_.readNormal(in);
        solveWords_ = e.text(in.name(30));
        exit_.read(in);
        exitSpot_ = in.rect();
        rightChannel_ = in.u16();
        wrongChannel_ = in.u16();
        enterKeepsEmpty_ = in.u8() != 0;
        needsEnter_ = in.u8() != 0;
        tellsTyped_ = e.has(Feature::typedLettersTold);
        boxes_.resize(in.u16());
        for (Box& b : boxes_) {
            b.area = in.rect();
            for (std::string& answer : b.answers) answer = in.name(20);
            b.flag = in.s16();
            b.rightSound = in.name();
            b.rightVolume = in.u16();
            b.rightWords = e.text(in.name(30));
            b.wrongSound = in.name();
            b.wrongVolume = in.u16();
            b.wrongWords = e.text(in.name(30));
        }
    }

    // As the original does: over a box not being typed in and not yet answered, the blue arrow (22), lit; a click
    // there empties the box being typed in and takes the typing to that one.
    size_t otherBoxAt(int32_t x, int32_t y) const {
        for (size_t i = 0; i < boxes_.size(); ++i) {
            if (i != current_ && !boxes_[i].right && boxes_[i].area.contains(x, y)) return i;
        }
        return boxes_.size();
    }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || stage_ != Stage::Typing) return -1;
        return otherBoxAt(x, y) < boxes_.size() ? (form_ == 8 ? 1 : 22) : -1;
    }
    bool tap(Engine&, int32_t x, int32_t y) override {
        if (state != State::Run || stage_ != Stage::Typing) return false;
        const size_t other = otherBoxAt(x, y);
        if (other < boxes_.size()) {
            boxes_[current_].text.clear();
            current_ = other;
            return true;
        }
        if (!exitSpot_.contains(x, y)) return false;
        leaving_ = true;
        state = State::Trigger;
        return true;
    }

    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            for (Box& b : boxes_) {
                b.text.clear();
                b.right = false;
            }
            current_ = 0;
            if (form_ != 0) restoreKept(e);
            stage_ = boxes_.empty() ? Stage::Done : Stage::Typing;
            leaving_ = false;
            cursorOn_ = true;
            nextBlinkMs_ = now + blinkMs_;
            e.setHeldItem(-1);
            state = State::Run;
        }
        if (state == State::Trigger) {
            if (leaving_) exit_.apply(e); else solved_.apply(e);
            finish();
            return;
        }
        switch (stage_) {
            case Stage::Typing:
                type(e, now);
                break;
            case Stage::RightSound:
                if (e.soundPlaying(rightChannel_)) break;
                if (std::all_of(boxes_.begin(), boxes_.end(), [](const Box& b) { return b.right; })) {
                    if (silent(solveSound_.name)) {
                        state = State::Trigger;
                    } else {
                        solveSound_.play(e);
                        if (!solveWords_.empty()) e.showSpoken(solveWords_);
                        stage_ = Stage::Done;
                    }
                } else {
                    stage_ = Stage::Typing;  // (the next box was taken up as the answer was judged)
                }
                break;
            case Stage::WrongSound:
                if (e.soundPlaying(wrongChannel_)) break;
                if (wrongBox_ < boxes_.size()) boxes_[wrongBox_].text.clear();
                stage_ = Stage::Typing;
                break;
            case Stage::Done:
                if (!e.soundPlaying(solveSound_.channel)) state = State::Trigger;
                break;
        }
        if (form_ != 0) keepAnswers(e);
        for (Box& b : boxes_) draw(e, b);
    }


private:
    enum class Stage { Typing, RightSound, WrongSound, Done };
    static constexpr size_t kMostTyped = 13, kMostTypedFixedBoxes = 15;

    // Game 8's fixed form (see above); its shared sounds and words are given to every box.
    void readFixedBoxes(In& in, Engine& e) {
        font_ = in.u16();
        blinkMs_ = std::max<uint16_t>(in.u16(), 1);
        boxes_.resize(std::min<uint16_t>(in.u16(), 5));
        std::array<Box, 5> all{};
        for (Box& b : all) b.area = in.rect();
        for (Box& b : all) {
            for (std::string& answer : b.answers) answer = in.name(20);
            b.flag = in.s16();
        }
        // (In game 8: the three words are handed to the caption writer as the record holds them, never looked up
        // in the text table, and written only with captions on (showSpoken).)
        (void)e;
        const auto words = [](const std::string& field) { return field; };
        SoundRef right, wrong;
        right.readNormal(in);
        const std::string rightWords = words(in.name(30));
        wrong.readNormal(in);
        const std::string wrongWords = words(in.name(30));
        solved_.read(in);
        solveSound_.readNormal(in);
        solveWords_ = words(in.name(30));
        exit_.read(in);
        exitSpot_ = in.rect();
        rightChannel_ = right.channel;
        wrongChannel_ = wrong.channel;
        for (size_t i = 0; i < boxes_.size(); ++i) {
            boxes_[i] = all[i];
            boxes_[i].rightSound = right.name;
            boxes_[i].rightVolume = uint16_t(right.volume);
            boxes_[i].rightWords = rightWords;
            boxes_[i].wrongSound = wrong.name;
            boxes_[i].wrongVolume = uint16_t(wrong.volume);
            boxes_[i].wrongWords = wrongWords;
        }
        cursor_ = '-';
        allowed_ = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 ";
        enterKeepsEmpty_ = false;
        needsEnter_ = true;
    }
    // The kept answers of this scene: the box being typed in, then each right box's text.
    std::string keptKey(Engine& e) const { return "quiz answers " + std::to_string(e.currentScene().scene); }
    void restoreKept(Engine& e) {
        const std::string kept = e.keptTextOf(keptKey(e));
        if (kept.empty()) return;
        std::vector<std::string> parts(1);
        for (char c : kept) {
            if (c == '\n') parts.emplace_back(); else parts.back().push_back(c);
        }
        current_ = std::min<size_t>(size_t(std::atoi(parts[0].c_str())), boxes_.empty() ? 0 : boxes_.size() - 1);
        for (size_t i = 0; i < boxes_.size() && i + 1 < parts.size(); ++i) {
            boxes_[i].text = parts[i + 1];
            boxes_[i].right = !parts[i + 1].empty();
        }
    }
    void keepAnswers(Engine& e) {
        std::string out = std::to_string(current_);
        for (const Box& b : boxes_) {
            std::string text = b.right ? b.text : std::string();
            if (!text.empty() && text.back() == cursor_) text.pop_back();
            out += "\n" + text;
        }
        e.keptText(keptKey(e)) = out;
    }
    int form_ = 0;
    static constexpr int32_t kWidthMargin = 20;
    struct Box {
        Rect area;
        std::array<std::string, 3> answers;
        int16_t flag = kNoFlag;
        std::string rightSound, wrongSound, rightWords, wrongWords;
        uint16_t rightVolume = 100, wrongVolume = 100;
        std::string text, shown;
        bool right = false;
        std::shared_ptr<const Surface> surface;
    };

    static std::string folded(std::string s) {
        for (char& c : s) {
            if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
        }
        return s;
    }
    bool matches(const Box& b) const {
        const std::string typed = folded(b.text);
        for (const std::string& answer : b.answers) {
            if (!answer.empty() && typed == folded(answer)) return true;
        }
        return false;
    }
    void nextBox() {
        for (size_t step = 1; step <= boxes_.size(); ++step) {
            const size_t next = (current_ + step) % boxes_.size();
            if (!boxes_[next].right) {
                current_ = next;
                return;
            }
        }
    }
    // As the original does: a right answer moves the typing on to the next box still to answer before its
    // sound is heard; a wrong one stays in its box while its sound is heard, and the box is emptied after.
    void judge(Engine& e, Box& b, bool right) {
        if (right) {
            b.right = true;
            if (!b.text.empty() && b.text.back() == cursor_) b.text.pop_back();
            if (b.flag != kNoFlag) e.setFlag(b.flag, 1);
            nextBox();
            if (!silent(b.rightSound)) e.playSound(b.rightSound, rightChannel_, 1, b.rightVolume);
            if (!b.rightWords.empty()) e.showSpoken(b.rightWords);
            stage_ = Stage::RightSound;
        } else {
            if (!b.text.empty() && b.text.back() == cursor_) b.text.pop_back();
            wrongBox_ = size_t(&b - boxes_.data());
            if (!silent(b.wrongSound)) e.playSound(b.wrongSound, wrongChannel_, 1, b.wrongVolume);
            if (!b.wrongWords.empty()) e.showSpoken(b.wrongWords);
            stage_ = Stage::WrongSound;
        }
    }

    void type(Engine& e, uint32_t now) {
        Box& b = boxes_[current_];
        if (takes_.empty()) {
            for (char c : e.fonts().writable(font_)) {
                if (allowed_.empty() || allowed_.find(c) != std::string::npos) takes_.push_back(c);
            }
        }
        e.requestKeyboard(b.area, takes_);
        const int key = e.takeKey();
        if (key >= 0) {
            if (!b.text.empty() && b.text.back() == cursor_) b.text.pop_back();
            if (key == kBackspace) {
                if (!b.text.empty()) b.text.pop_back();
            } else if (key == kEnter) {
                if (!b.text.empty()) judge(e, b, matches(b));
                else if (!enterKeepsEmpty_) nextBox();
            } else if (b.text.size() <= (form_ == 8 ? kMostTypedFixedBoxes : kMostTyped) && e.fonts().width(font_, b.text) < b.area.width() - kWidthMargin &&
                       (allowed_.empty() || allowed_.find(char(key)) != std::string::npos)) {
                b.text.push_back(char(key));
                if (!needsEnter_) {
                    size_t longest = 0;
                    for (const std::string& answer : b.answers) longest = std::max(longest, answer.size());
                    if (matches(b)) judge(e, b, true);
                    else if (b.text.size() >= longest) judge(e, b, false);
                }
            }
        }
        if (stage_ != Stage::Typing) return;
        Box& typing = boxes_[current_];
        if (cursorOn_) {
            if (typing.text.empty() || typing.text.back() != cursor_) typing.text.push_back(cursor_);
        } else if (!typing.text.empty() && typing.text.back() == cursor_) {
            typing.text.pop_back();
        }
        if (now >= nextBlinkMs_) {
            cursorOn_ = !cursorOn_;
            nextBlinkMs_ = now + blinkMs_;
        }
    }

    void draw(Engine& e, Box& b) {
        if (b.area.right <= b.area.left || font_ >= e.fonts().count()) return;
        const Fonts& fonts = e.fonts();
        // (Game 12: the text is written from the box's left, each letter's own bottom row on the box's bottom row as
        // the record gives it, as the password puzzle of games 10, 11, 14 and 15 writes.)
        if (e.has(Feature::passwordTextFromBoxLeft)) {
            const int32_t tall = std::max(fonts.tallest(font_), 1);
            if (!b.surface || b.shown != b.text) {
                Surface s(b.area.width() + 1, tall, 0);
                fonts.draw(s, font_, 0, tall - 1, b.text, s.bounds(), true);
                b.surface = std::make_shared<const Surface>(std::move(s));
                b.shown = b.text;
            }
            e.draw({kPuzzleZ, b.surface, b.surface->bounds(), b.area.left, b.area.bottom - (tall - 1)});
            return;
        }
        const int32_t height = std::max(fonts.letterHeight(font_) + 3, 1);
        if (!b.surface || b.shown != b.text) {
            Surface s(b.area.width() + 1, height, 0);
            fonts.draw(s, font_, 0, 0, b.text, s.bounds());
            b.surface = std::make_shared<const Surface>(std::move(s));
            b.shown = b.text;
        }
        // The line of text sits on the bottom edge of its box, as the password puzzle's does.
        e.draw({kPuzzleZ, b.surface, b.surface->bounds(), b.area.left, b.area.bottom + 1 - height});
    }

    uint16_t font_ = 0, blinkMs_ = 500;
    char cursor_ = '-';
    std::string allowed_, takes_, solveWords_;
    Outcome solved_, exit_;
    SoundRef solveSound_;
    Rect exitSpot_;
    uint16_t rightChannel_ = 0, wrongChannel_ = 0;
    bool enterKeepsEmpty_ = false, needsEnter_ = false;
    bool tellsTyped_ = false;  // (game 17: the tests' texts "typed" and "right" too)
    std::vector<Box> boxes_;
    size_t current_ = 0, wrongBox_ = size_t(-1);
    Stage stage_ = Stage::Typing;
    bool leaving_ = false, cursorOn_ = true;
    uint32_t nextBlinkMs_ = 0;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/word_puzzles.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    std::string testText(const std::string& name) const override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
#endif
};

// A grid of letters with words to find, one word at a time, each with a grid picture of its own: a click chooses a
// letter that is the first or touches one already chosen (along a row or column), and a click on a chosen letter lets
// it go (all of them, if it joined two others). When as many letters as the word has are chosen, the word is found if
// they are its cells (its film plays over the grid, then its flag is set and the next word comes), else they all go.
// When every word is found: the picture of the solved grid while the closing sound plays, then the solved scene. The
// way out sets its flag and leaves.
//
// The layout is game 13's (field by field: the words' three pictures, their cells, their flag and their letters'
// places; then the ways out and four sounds); the game's record reads to the byte. As in
// the original (game 13): the word in play is the first whose flag is not yet set, and letters join along rows
// and columns only. As in game 13: the grid's cells
// measured from the first word's first letter, the letters' highlight (the same place on the word's highlighted
// picture), the found film played over the view at its origin.
class WordFindPuzzle : public Puzzle {
public:
    Rect exitArea() const override { return state == State::Run && !allFound_ ? exits_.area() : Rect{}; }
    int32_t exitShape() const override { return exits_.shape(); }
    void read(In& in) override {
        shape_ = in.u16();
        in.skip(4);
        gapX_ = in.u16();
        gapY_ = in.u16();
        in.skip(0x20);
        solvedScene_.scene = in.u16();
        solvedFlag_.label = in.s16();
        solvedFlag_.value = in.u8();
        solutionImage_ = in.name();
        words_.resize(in.u16());
        for (Word& w : words_) {
            w.grid = in.name();
            w.highlight = in.name();
            w.film = in.name();
            w.answer.resize(in.u16());
            for (auto& [cx, cy] : w.answer) {
                cx = in.s16();
                cy = in.s16();
            }
            w.flag = in.s16();
            w.letters.resize(in.u16());
            for (Rect& r : w.letters) r = in.rect();
        }
        exits_.read(in);
        for (SpokenSoundBlock& s : sounds_) s.read(in);
    }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || allFound_ || filmPlaying_) return -1;
        return letterAt(x, y) >= 0 ? shape_ : -1;
    }
    bool partShapeFromData() const override { return true; }
    bool partLit(int32_t, int32_t) const override { return true; }

    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || allFound_) return false;
        if (filmPlaying_) return true;
        const int i = letterAt(x, y);
        if (i >= 0) {
            const Word& w = words_[current_];
            const auto at = cellOf(w.letters[size_t(i)]);
            int touching = 0;
            for (size_t k = 0; k < chosen_.size(); ++k) {
                if (chosen_[k] && int(k) != i && adjacent(at, cellOf(w.letters[k]))) ++touching;
            }
            if (chosen_[size_t(i)]) {
                chosen_[size_t(i)] = false;
                if (touching >= 2) std::fill(chosen_.begin(), chosen_.end(), false);
            } else if (std::none_of(chosen_.begin(), chosen_.end(), [](bool b) { return b; }) || touching >= 1) {
                chosen_[size_t(i)] = true;
                if (!sounds_[0].names.empty()) sounds_[0].play(e);
            }
            return true;
        }
        if (exits_.contains(x, y)) {
            leaving_ = true;
            state = State::Trigger;
            return true;
        }
        return false;
    }

    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            current_ = 0;
            while (current_ < words_.size() && words_[current_].flag != kNoFlag && e.flag(words_[current_].flag, 1)) ++current_;
            allFound_ = current_ >= words_.size();
            filmPlaying_ = leaving_ = ending_ = false;
            load(e);
            e.setHeldItem(-1);
            state = State::Run;
        }
        // (Game 13: after the last word's film the grid gives way to the record's picture of the
        // solved grid while the fourth sound plays; once its channel is free the solved scene comes, with the
        // record's solved flag; with no solved scene (9999) the puzzle stays as it is.)
        if (ending_ && state == State::Run) {
            if (sounds_[3].playing(e) || solvedScene_.scene == kNoScene) {
                if (grid_) e.draw({kPuzzleZ, grid_, grid_->bounds(), 0, 0});
                return;
            }
        }
        if (state == State::Trigger || (allFound_ && state == State::Run)) {
            if (leaving_ || !allFound_) {
                exits_.apply(e);
            } else {
                if (solvedFlag_.label != kNoFlag) e.setFlag(solvedFlag_);
                e.changeScene(solvedScene_);
            }
            finish();
            return;
        }
        Word& w = words_[current_];
        if (filmPlaying_) {
            const uint32_t frame = film_ ? (now - filmStartMs_) / std::max<uint32_t>(film_->frameTimeMs(), 1) : 0;
            if (!film_ || frame >= film_->frameCount()) {
                filmPlaying_ = false;
                film_.reset();
                if (w.flag != kNoFlag) e.setFlag(w.flag, 1);
                ++current_;
                allFound_ = current_ >= words_.size();
                if (!allFound_) {
                    load(e);
                } else {
                    ending_ = true;
                    grid_ = !solutionImage_.empty() && e.resources().has(solutionImage_) ? e.resources().image(solutionImage_) : grid_;
                    sounds_[3].play(e);
                    if (grid_) e.draw({kPuzzleZ, grid_, grid_->bounds(), 0, 0});
                }
                return;
            }
            if (int32_t(frame) != filmFrame_ && e.drawing()) {
                filmShown_ = std::make_shared<const Surface>(toSurface(film_->frame(frame), true));
                filmFrame_ = int32_t(frame);
            }
        } else {
            const size_t count = size_t(std::count(chosen_.begin(), chosen_.end(), true));
            if (count == w.answer.size() && count > 0) {
                bool right = true;
                for (size_t k = 0; k < chosen_.size() && right; ++k) {
                    if (!chosen_[k]) continue;
                    const auto at = cellOf(w.letters[k]);
                    right = std::find(w.answer.begin(), w.answer.end(), at) != w.answer.end();
                }
                if (right) {
                    sounds_[1].play(e);  // (the second sound as a word is found)
                    film_ = !w.film.empty() && e.resources().hasVideo(w.film) ? e.resources().video(w.film) : nullptr;
                    // (Game 13: the word's film, opened ahead, is played now, its track with it; see
                    // Engine::playPuzzleFilmTrack.)
                    if (film_) e.playPuzzleFilmTrack(w.film);
                    filmPlaying_ = true;
                    filmStartMs_ = now;
                    filmFrame_ = -1;
                    filmShown_.reset();
                } else {
                    std::fill(chosen_.begin(), chosen_.end(), false);
                }
            }
        }
        if (grid_) e.draw({kPuzzleZ, grid_, grid_->bounds(), 0, 0});
        if (highlight_) {
            for (size_t k = 0; k < chosen_.size(); ++k) {
                if (chosen_[k]) e.draw({kPuzzleZ + 1, highlight_, w.letters[k], w.letters[k].left, w.letters[k].top});
            }
        }
        if (filmPlaying_ && filmShown_) e.draw({kPuzzleZ + 2, filmShown_, filmShown_->bounds(), 0, 0});
    }

private:
    using Cell = std::pair<int16_t, int16_t>;
    struct Word {
        std::string grid, highlight, film;
        std::vector<Cell> answer;
        int16_t flag = kNoFlag;
        std::vector<Rect> letters;
    };
    void load(Engine& e) {
        grid_.reset();
        highlight_.reset();
        chosen_.clear();
        if (current_ >= words_.size()) return;
        const Word& w = words_[current_];
        if (e.resources().has(w.grid)) grid_ = e.resources().image(w.grid);
        if (!w.highlight.empty() && e.resources().has(w.highlight)) highlight_ = e.resources().image(w.highlight);
        chosen_.assign(w.letters.size(), false);
    }
    // A letter's cell, measured from the first word's first letter, the spacing being a letter's size (as the record
    // keeps rectangles, one less than the pixels) and the record's gap.
    Cell cellOf(const Rect& r) const {
        if (words_.empty() || words_[0].letters.empty()) return {0, 0};
        const Rect& origin = words_[0].letters[0];
        const int32_t pitchX = std::max<int32_t>(gapX_ + origin.width() - 1, 1), pitchY = std::max<int32_t>(gapY_ + origin.height() - 1, 1);
        return {int16_t((r.left - origin.left) / pitchX), int16_t((r.top - origin.top) / pitchY)};
    }
    static bool adjacent(const Cell& a, const Cell& b) { return std::abs(a.first - b.first) + std::abs(a.second - b.second) == 1; }
    int letterAt(int32_t x, int32_t y) const {
        if (current_ >= words_.size()) return -1;
        const std::vector<Rect>& letters = words_[current_].letters;
        for (size_t i = 0; i < letters.size(); ++i) {
            if (letters[i].contains(x, y)) return int(i);
        }
        return -1;
    }

    int32_t shape_ = 0, gapX_ = 0, gapY_ = 0;
    SceneChange solvedScene_;
    std::vector<Word> words_;
    ExitZones exits_;
    std::array<SpokenSoundBlock, 4> sounds_;
    Flag solvedFlag_;
    std::string solutionImage_;
    std::shared_ptr<const Surface> grid_, highlight_, filmShown_;
    std::unique_ptr<Video> film_;
    std::vector<bool> chosen_;
    size_t current_ = 0;
    bool allFound_ = false, filmPlaying_ = false, leaving_ = false, ending_ = false;
    uint32_t filmStartMs_ = 0;
    int32_t filmFrame_ = -1;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/word_puzzles.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    int letterAtCell(const Word& w, const Cell& cell) const;
#endif
};

// The decoder: keys typed are looked up in a table of substitutions (up to four keys giving up to four characters, the
// keys compared without regard to case); each match adds its output to a line written over the scene. The line must
// come to one of the record's words. A key that starts no substitution, Enter, or a line grown past its most clears the
// line, with a film over it and a sound. With no table, every key adds a random letter (A to Y). (Layout and behavior
// of game 14: the keys are taken as typed, so a small letter matches no key (the keys and words are made capitals, the
// outputs not); one line is kept for the whole game, with the scene of the decoder that last kept it, and taken back
// only by a decoder of that scene (it is in the saved game); the way out works while the clearing film plays; the line
// is written from x with each letter's own bottom row on y, clipped at the screen's right edge. The keys taken are
// letters, digits and the original's own list of signs and accented letters, as far as the puzzle's typeface can write
// them.)
class DecoderPuzzle : public Puzzle {
public:
    void read(In& in) override {
        keepsLine_ = in.u8() != 0;
        takesLine_ = in.u8() != 0;
        font_ = in.u16();
        x_ = in.s32();
        y_ = in.s32();
        most_ = in.s16();
        words_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (std::string& w : words_) w = upper(in.pieces(kWordSize));
        subs_.resize(size_t(std::max<int16_t>(in.s16(), 0)) / 2);
        for (Sub& s : subs_) {
            s.keys = upper(in.pieces(kSubSize));
            s.output = in.pieces(kSubSize);
        }
        typeSound_.read(in);
        decodeSound_.read(in);
        clearFilm_ = in.name();
        clearArea_ = in.rect();
        clearSound_.read(in);
        readSceneFrameFlag(in, solved_);
        solveSound_.read(in);
        readFirstWayOut(in, way_);
    }
    Rect exitArea() const override { return state == State::Run ? way_.area : Rect{}; }
    int32_t exitShape() const override { return way_.shape != 0 ? way_.shape : 9; }
    bool tap(Engine&, int32_t x, int32_t y) override {
        if (state != State::Run || solvedNow_ || !way_.area.contains(x, y)) return false;
        leaving_ = true;
        state = State::Trigger;
        return true;
    }
    void execute(Engine& e) override {
        if (state == State::Begin) begin(e);
        if (state == State::Trigger) {
            if (!leaving_ && solveSound_.playing(e)) return;  // (the words for solving are heard out)
            const Flag& f = leaving_ ? way_.flag : solved_.flag;
            e.setFlag(f);
            e.changeScene(leaving_ ? way_.change : solved_.change);
            finish();
            return;
        }
        if (decodeWaits_ && !typeSound_.playing(e)) {  // (the two sounds share a channel)
            decodeSound_.play(e);
            decodeWaits_ = false;
        }
        if (solvedNow_) {
            clearing_ = false;
            solveSound_.play(e);
            state = State::Trigger;
            return;
        }
        if (clearing_) {
            if (!clearSound_.playing(e)) clearSound_.play(e);
            if (!stepClearFilm(e)) clearing_ = false;
        } else {
            typing(e);
        }
        if (keepsLine_) keepLine(e);
        draw(e);
    }

private:
    static constexpr size_t kWordSize = 100, kSubSize = 4;
    static constexpr int kEnter = 13;
    struct Sub {
        std::string keys, output;
    };

    static std::string upper(std::string s) {
        for (char& c : s) {
            if (c >= 'a' && c <= 'z') c = char(c - 32);
        }
        return s;
    }
    static bool accepted(uint8_t c) {
        static const std::string kSigns = std::string("\b\r .,?!/$()&:;+%=-");
        static const uint8_t kHigh[] = {0x80, 0x9c, 0xa1, 0xbf, 0xc0, 0xc4, 0xc7, 0xc9, 0xd1, 0xd6, 0xdc, 0xdf, 0xe0, 0xe1, 0xe2, 0xe4,
                                        0xe7, 0xe8, 0xe9, 0xea, 0xeb, 0xed, 0xee, 0xef, 0xf1, 0xf3, 0xf4, 0xf6, 0xf9, 0xfa, 0xfb, 0xfc};
        if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) return true;
        if (kSigns.find(char(c)) != std::string::npos) return true;
        return std::find(std::begin(kHigh), std::end(kHigh), c) != std::end(kHigh);
    }
    static constexpr const char* kKept = "decoder line ";  // (the original's one kept line: its
                                                           // scene plus one, its text)
    void begin(Engine& e) {
        state = State::Run;
        line_.clear();
        const std::string key = kKept;
        const int32_t scene = int32_t(e.currentScene().scene) + 1;
        if (takesLine_ && e.remembered(key + "scene") == scene) {
            const int32_t n = e.remembered(key + "length");
            for (int32_t i = 0; i < n; ++i) line_.push_back(char(e.remembered(key + std::to_string(i))));
        }
        if (keepsLine_) e.remembered(key + "scene") = scene;
        pending_.clear();
        decodeWaits_ = clearing_ = solvedNow_ = leaving_ = false;
        takes_.clear();
    }
    void keepLine(Engine& e) {
        const std::string key = kKept;
        e.remembered(key + "length") = int32_t(line_.size());
        for (size_t i = 0; i < line_.size(); ++i) e.remembered(key + std::to_string(i)) = uint8_t(line_[i]);
    }
    void typing(Engine& e) {
        if (takes_.empty()) {
            for (char c : e.fonts().writable(font_ < e.fonts().count() ? font_ : 0)) {
                if (accepted(uint8_t(c))) takes_.push_back(c);
            }
            for (char c : std::string("\b\r")) {
                if (takes_.find(c) == std::string::npos) takes_.push_back(c);
            }
        }
        const Rect view = e.boot().viewport;
        e.requestKeyboard({0, 0, view.width(), view.height()}, takes_);
        int key = e.takeKey();
        if (key < 0 || !accepted(uint8_t(key))) return;
        typeSound_.play(e);
        pending_.push_back(char(key));
        bool clear = int32_t(line_.size()) > most_ || key == kEnter;
        if (!clear) {
            bool none = false;
            if (decode(e, none)) {
                if (typeSound_.playing(e)) decodeWaits_ = true;
                else decodeSound_.play(e);
                for (const std::string& w : words_) solvedNow_ = solvedNow_ || w == line_;
            }
            clear = none;
        }
        if (clear) startClearing(e);
    }
    // True when the keys pending made a substitution; none is set when they cannot begin any.
    bool decode(Engine& e, bool& none) {
        none = false;
        if (subs_.empty()) {
            line_.push_back(char('A' + krol::UniformInt<int>(0, 24)(e.random())));
            pending_.clear();
            return true;
        }
        for (const Sub& s : subs_) {
            if (s.keys != pending_) continue;
            line_ += s.output;
            pending_.clear();
            return true;
        }
        for (const Sub& s : subs_) {
            if (s.keys.compare(0, pending_.size(), pending_) == 0) return false;
        }
        none = true;
        pending_.clear();
        return false;
    }
    void startClearing(Engine& e) {
        line_.clear();
        pending_.clear();
        film_.reset();
        if (!clearFilm_.empty()) {
            try {
                film_ = e.resources().video(clearFilm_);
            } catch (const Error&) {
                film_.reset();
            }
        }
        if (film_ && film_->frameCount() > 0) {
            clearing_ = true;
            filmStartMs_ = e.totalTimeMs();
            filmShown_ = -1;
        }
    }
    // Steps the clearing film; false once it has played through.
    bool stepClearFilm(Engine& e) {
        if (!film_) return false;
        return stepFilmOnce(e, film_, filmPicture_, filmStartMs_, filmShown_);
    }
    void draw(Engine& e) {
        if (!e.drawing()) return;
        if (clearing_) {
            if (filmPicture_) e.draw({kPuzzleZ, filmPicture_, filmPicture_->bounds(), clearArea_.left, clearArea_.top});
            return;
        }
        if (line_.empty() || font_ >= e.fonts().count()) return;
        const Fonts& fonts = e.fonts();
        const int32_t tall = std::max(fonts.tallest(font_), 1), width = kScreenWidth - x_;
        if (width <= 0) return;
        if (line_ != written_ || !picture_) {
            written_ = line_;
            picture_ = std::make_shared<Surface>(width, tall, 0);
            fonts.draw(*picture_, font_, 0, tall - 1, line_, picture_->bounds(), true);
        }
        e.draw({kPuzzleZ, picture_, picture_->bounds(), x_, y_ - tall + 1});  // (y is each letter's own bottom row)
    }

    bool keepsLine_ = false, takesLine_ = false;
    uint16_t font_ = 0;
    int32_t x_ = 0, y_ = 0;
    int16_t most_ = 0;
    std::vector<std::string> words_;
    std::vector<Sub> subs_;
    SpokenSoundBlock typeSound_, decodeSound_, clearSound_, solveSound_;
    std::string clearFilm_;
    Rect clearArea_;
    SceneAndFlag solved_;
    WayOut way_;

    std::string line_, pending_, takes_, written_;
    bool decodeWaits_ = false, clearing_ = false, solvedNow_ = false, leaving_ = false;
    std::unique_ptr<Video> film_;
    std::shared_ptr<const Surface> filmPicture_;
    std::shared_ptr<Surface> picture_;
    uint32_t filmStartMs_ = 0;
    int64_t filmShown_ = -1;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/word_puzzles.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    std::string testText(const std::string& name) const override;
    bool typeOut(const std::string& word, size_t at, std::string& keys) const;
#endif
};

// Hangman: a word is picked by chance among the record's at each visit; letters are clicked on an alphabet, each with
// its own sound, marked as used and written in a row of those played; a right one shows in the word's blanks, a wrong
// one adds a stage to the figure; the right or wrong sound follows a second later. The word filled wins; the letters
// played in the record's own sequence, as many as it has, lead elsewhere; the figure finished loses (the word is then
// shown for two seconds). Each outcome plays its line before its scene.
// (Layout of game 14; the record lengths agree for the game's records.) As in the original (game 14): the outcome is
// settled as soon as a letter decides it, before the right or wrong sound, a finished figure before a filled word
// before the sequence; the original keeps a table of words used, but tied to a scene mark that is never set, so it is
// emptied at every visit and any word may come again.
class HangmanPuzzle : public Puzzle {
public:
    void read(In& in) override {
        board_ = in.name();
        lettersImage_ = in.name();
        letterShape_ = in.u16();
        words_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (std::string& w : words_) w = in.name();
        stages_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Rect& r : stages_) r = in.rect();
        figure_ = in.rect();
        blanks_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Rect& r : blanks_) r = in.rect();
        playedRow_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Rect& r : playedRow_) r = in.rect();
        letters_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Letter& l : letters_) {
            l.letter = char(in.u8());
            l.place = in.rect();
            l.usedArt = in.rect();
            l.glyph = in.rect();
            l.sound = in.name();
        }
        letterChannel_ = uint16_t(in.s16());
        letterLoops_ = in.s32();
        letterVolume_ = uint16_t(in.s16());
        rightSound_.read(in);
        wrongSound_.read(in);
        showSound_.read(in);
        sequence_ = in.name();
        for (SoundedEnding* o : {&bySequence_, &won_, &lost_}) {
            readSceneFrameFlag(in, *o);
            o->sound.read(in);
        }
        readFirstWayOut(in, way_);
    }
    Rect exitArea() const override { return state == State::Run ? way_.area : Rect{}; }
    int32_t exitShape() const override { return way_.shape != 0 ? way_.shape : 9; }
    // (Its pointers are numbers of its record's: see Record::partShapeFromData.)
    bool partShapeFromData() const override { return true; }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run) return -1;
        const int i = letterAt(x, y);
        return i >= 0 && !letters_[size_t(i)].used ? int32_t(letterShape_) : -1;
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run) return false;
        if (way_.area.contains(x, y)) {
            flagThenScene(e, way_);
            finish();
            return true;
        }
        const int i = letterAt(x, y);
        if (i < 0 || letters_[size_t(i)].used) return false;
        guess(e, size_t(i));
        return true;
    }
    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) begin(e);
        if (state == State::Run) {
            if (feedback_ && now >= feedbackAtMs_) {
                feedback_->play(e);
                feedback_ = nullptr;
            } else if (!sequence_.empty() && played_.size() == sequence_.size()) {
                sequenceDone_ = true;
            }
            judge(e, now);
        }
        if (state == State::Trigger && ending_) {
            if (lostNow_ && now < shownUntilMs_) {
                draw(e);
                return;
            }
            if (!endingSaid_) {
                ending_->sound.play(e);
                endingSaid_ = true;
            } else if (!ending_->sound.playing(e)) {
                e.changeScene(ending_->change);
                e.setFlag(ending_->flag);
                finish();
                return;
            }
        }
        draw(e);
    }

private:
    struct Letter {
        char letter = 0;
        Rect place, usedArt, glyph;
        std::string sound;
        bool used = false;
    };

    int letterAt(int32_t x, int32_t y) const {
        for (size_t i = 0; i < letters_.size(); ++i) {
            if (!letters_[i].place.empty() && letters_[i].place.contains(x, y)) return int(i);
        }
        return -1;
    }
    Rect glyphOf(char c) const {
        for (const Letter& l : letters_) {
            if (l.letter == c) return l.glyph;
        }
        return {};
    }
    void begin(Engine& e) {
        state = State::Run;
        if (!words_.empty()) {
            // (In game 14: the word played is the text the autotext, else the conversation texts, has under the
            // record's name, the name itself when neither has one; the count of its letters played stays the name's.
            // None of the game's hangman names is a key in either table. A text shorter than the name is read on past
            // its end, in the original's own text buffer: its closing zero, then bytes it never wrote, which take the
            // leftover byte (leftover::kByte, DD-031); no alphabet letter is either, so those places are never filled.)
            const std::string& name = words_[krol::UniformInt<size_t>(0, words_.size() - 1)(e.random())];
            word_ = e.spokenText(name);
            if (word_.empty()) word_ = name;
            if (word_.size() < name.size()) {
                word_.push_back('\0');
                word_.resize(name.size(), char(krol::leftover::kByte));
            }
            word_.resize(name.size());
        }
        for (Letter& l : letters_) l.used = false;
        played_.clear();
        shown_.assign(word_.size(), false);
        wrong_ = 0;
        lostNow_ = sequenceDone_ = endingSaid_ = false;
        feedback_ = nullptr;
        ending_ = nullptr;
    }
    void guess(Engine& e, size_t i) {
        Letter& l = letters_[i];
        l.used = true;
        if (!silentName(l.sound)) e.playSound(l.sound, letterChannel_, uint32_t(std::max<int32_t>(letterLoops_, 1)), letterVolume_);
        played_.push_back(l.letter);
        bool right = false;
        for (size_t k = 0; k < word_.size(); ++k) {
            if (word_[k] != l.letter) continue;
            shown_[k] = true;
            right = true;
        }
        if (!right) ++wrong_;
        feedback_ = right ? &rightSound_ : &wrongSound_;
        feedbackAtMs_ = e.totalTimeMs() + 1000;
    }
    void judge(Engine& e, uint32_t now) {
        bool bySequence = sequenceDone_;
        for (size_t k = 0; bySequence && k < played_.size(); ++k) bySequence = k < sequence_.size() && played_[k] == sequence_[k];
        bool all = !shown_.empty();
        for (bool s : shown_) all = all && s;
        if (wrong_ >= int32_t(stages_.size()) && !lostNow_ && !stages_.empty()) {
            lostNow_ = true;
            showSound_.play(e);
            shownUntilMs_ = now + 2000;
        }
        // A figure finished beats a word filled, which beats the sequence.
        ending_ = lostNow_ ? &lost_ : all ? &won_ : bySequence ? &bySequence_ : nullptr;
        if (ending_) state = State::Trigger;
    }
    void draw(Engine& e) {
        if (!e.drawing()) return;
        if (!boardPicture_) boardPicture_ = e.resources().image(board_);
        if (!letterPicture_) letterPicture_ = e.resources().image(lettersImage_);
        for (const Letter& l : letters_) {
            if (l.used) e.draw({kPuzzleZ, boardPicture_, l.usedArt, l.place.left, l.place.top});
        }
        for (size_t k = 0; k < played_.size() && k < playedRow_.size(); ++k) {
            e.draw({kPuzzleZ, letterPicture_, glyphOf(played_[k]), playedRow_[k].left, playedRow_[k].top});
        }
        for (size_t k = 0; k < shown_.size() && k < blanks_.size(); ++k) {
            if (shown_[k] || lostNow_) e.draw({kPuzzleZ, letterPicture_, glyphOf(word_[k]), blanks_[k].left, blanks_[k].top});
        }
        if (wrong_ > 0 && size_t(wrong_) <= stages_.size()) {
            e.draw({kPuzzleZ, boardPicture_, stages_[size_t(wrong_) - 1], figure_.left, figure_.top});
        }
    }

    std::string board_, lettersImage_, sequence_;
    uint16_t letterShape_ = 0, letterChannel_ = 0, letterVolume_ = 100;
    int32_t letterLoops_ = 1;
    std::vector<std::string> words_;
    std::vector<Rect> stages_, blanks_, playedRow_;
    Rect figure_;
    std::vector<Letter> letters_;
    SpokenSoundBlock rightSound_, wrongSound_, showSound_;
    SoundedEnding bySequence_, won_, lost_;
    WayOut way_;

    std::string word_, played_;
    std::vector<bool> shown_;
    int32_t wrong_ = 0;
    bool lostNow_ = false, sequenceDone_ = false, endingSaid_ = false;
    const SpokenSoundBlock* feedback_ = nullptr;
    const SoundedEnding* ending_ = nullptr;
    uint32_t feedbackAtMs_ = 0, shownUntilMs_ = 0;
    std::shared_ptr<const Surface> boardPicture_, letterPicture_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/word_puzzles.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
#endif
};

// The letter grid: columns of cells, each column a letter, each row of the grid one place in a strip of letters. A
// click on one of a column's listed cells marks it (a row holds one mark; a click on the marked cell takes it away),
// shows the mark and writes the column's letter at the row's place in the strip. Solved when every row the record
// checks has its column marked (or, for a row that must stay empty, none). The marks are kept for the whole game,
// shared by every grid of this kind. (Layout and behavior of game 14: the marks are kept in one table of the original's
// own, not the record's, which every grid draws from; it is in the saved game, and a new game and a load clear it (the
// load then taking the saved one). A click is tried on the cells before the way out.)
class LetterGridPuzzle : public Puzzle {
public:
    void read(In& in) override {
        letters_ = in.name();
        marks_ = in.name();
        in.skip(1);  // (in game 14: kept by the grid and used by nothing)
        shape_ = in.u16();
        markArt_ = in.rect();
        gridX_ = in.s32();
        gridY_ = in.s32();
        gapY_ = in.s16();
        gapX_ = in.s16();
        columns_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Column& c : columns_) {
            c.letter = in.rect();
            c.rows.resize(size_t(std::max<int16_t>(in.s16(), 0)));
            for (int16_t& r : c.rows) r = in.s16();
        }
        targets_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (int16_t& t : targets_) t = in.s16();
        stripX_ = in.s32();
        stripY_ = in.s32();
        stripGap_ = in.s16();
        clickSound_.read(in);
        readSceneFrameFlag(in, solved_);
        solveSound_.read(in);
        readFirstWayOut(in, way_);
        if (columns_.size() > kMost) columns_.resize(kMost);
        if (targets_.size() > kMost) targets_.resize(kMost);
    }
    Rect exitArea() const override { return state == State::Run ? way_.area : Rect{}; }
    int32_t exitShape() const override { return way_.shape != 0 ? way_.shape : 9; }
    // (Its pointers are numbers of its record's: see Record::partShapeFromData.)
    bool partShapeFromData() const override { return true; }
    int32_t partShape(int32_t x, int32_t y) const override {
        size_t c = 0, r = 0;
        return state == State::Run && !solvedNow_ && cellAt(x, y, c, r) ? int32_t(shape_) : -1;
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || solvedNow_ || leaving_) return false;
        size_t c = 0, r = 0;
        if (!cellAt(x, y, c, r)) {
            if (!way_.area.contains(x, y)) return false;
            leaving_ = true;
            state = State::Trigger;
            return true;
        }
        int32_t& mark = e.remembered(markKey(r));
        mark = mark == int32_t(c) + 1 ? 0 : int32_t(c) + 1;  // (kept one more than the column; zero for none)
        clickSound_.play(e);
        solvedNow_ = isSolved(e);
        if (solvedNow_) state = State::Trigger;
        return true;
    }
    void execute(Engine& e) override {
        engine_ = &e;
        if (state == State::Begin) {
            state = State::Run;
            solvedNow_ = leaving_ = sounded_ = false;
        }
        if (state == State::Trigger) {
            if (leaving_) {
                flagThenScene(e, way_);
                finish();
                return;
            }
            if (!sounded_) {
                solveSound_.play(e);
                sounded_ = true;
            } else if (!solveSound_.playing(e)) {
                flagThenScene(e, solved_);
                finish();
                return;
            }
        }
        draw(e);
    }

private:
    static constexpr size_t kMost = 20;
    static constexpr int16_t kAnyColumn = -1, kNoColumn = -2;
    struct Column {
        Rect letter;
        std::vector<int16_t> rows;
    };
    static std::string markKey(size_t row) { return "letter grid mark " + std::to_string(row); }
    // Steps are taken by the art's stored size (its edges as the record gives them).
    static int32_t rawWidth(const Rect& r) { return r.empty() ? 0 : r.width() - 1; }
    static int32_t rawHeight(const Rect& r) { return r.empty() ? 0 : r.height() - 1; }
    Rect cellRect(size_t c, size_t r) const {
        const int32_t w = rawWidth(markArt_), h = rawHeight(markArt_);
        const int32_t x = gridX_ + int32_t(c) * (w + gapX_), y = gridY_ + int32_t(r) * (h + gapY_);
        return {x, y, x + w, y + h};
    }
    Rect stripRect(size_t r) const {
        if (columns_.empty()) return {};
        const int32_t w = rawWidth(columns_[0].letter), h = rawHeight(columns_[0].letter);
        const int32_t x = stripX_ + int32_t(r) * (w + stripGap_);
        return {x, stripY_, x + w, stripY_ + h};
    }
    bool cellAt(int32_t x, int32_t y, size_t& column, size_t& row) const {
        for (size_t c = 0; c < columns_.size(); ++c) {
            for (size_t r = 0; r < targets_.size(); ++r) {
                if (!cellRect(c, r).contains(x, y)) continue;
                const std::vector<int16_t>& rows = columns_[c].rows;
                if (std::find(rows.begin(), rows.end(), int16_t(r)) == rows.end()) continue;  // (only listed cells)
                column = c;
                row = r;
                return true;
            }
        }
        return false;
    }
    bool isSolved(Engine& e) const {
        for (size_t r = 0; r < targets_.size(); ++r) {
            const int16_t want = targets_[r];
            if (want == kAnyColumn) continue;
            const int32_t marked = e.remembered(markKey(r)) - 1;
            if (marked < 0 ? want != kNoColumn : marked != want) return false;
        }
        return true;
    }
    void draw(Engine& e) {
        if (!e.drawing()) return;
        if (!letterPicture_ && e.resources().has(letters_)) letterPicture_ = e.resources().image(letters_);
        if (!markPicture_ && !marks_.empty() && e.resources().has(marks_)) markPicture_ = e.resources().image(marks_);
        for (size_t r = 0; r < targets_.size(); ++r) {
            const int32_t c = e.remembered(markKey(r)) - 1;
            if (c < 0 || size_t(c) >= columns_.size()) continue;
            const Rect cell = cellRect(size_t(c), r);
            if (markPicture_) {
                e.draw({kPuzzleZ, markPicture_, {markArt_.left, markArt_.top, markArt_.left + cell.width(), markArt_.top + cell.height()}, cell.left, cell.top});
            }
            const Rect strip = stripRect(r);
            const Rect& letter = columns_[size_t(c)].letter;
            if (letterPicture_) {
                e.draw({kPuzzleZ, letterPicture_, {letter.left, letter.top, letter.left + strip.width(), letter.top + strip.height()}, strip.left, strip.top});
            }
        }
    }

    std::string letters_, marks_;
    uint16_t shape_ = 0;
    Rect markArt_;
    int32_t gridX_ = 0, gridY_ = 0, stripX_ = 0, stripY_ = 0;
    int16_t gapX_ = 0, gapY_ = 0, stripGap_ = 0;
    std::vector<Column> columns_;
    std::vector<int16_t> targets_;
    SpokenSoundBlock clickSound_, solveSound_;
    SceneAndFlag solved_;
    WayOut way_;
    bool solvedNow_ = false, leaving_ = false, sounded_ = false;
    Engine* engine_ = nullptr;
    std::shared_ptr<const Surface> letterPicture_, markPicture_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/word_puzzles.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
#endif
};

// Game 15's quiz: boxes to type answers into, each taking any of its answers whatever the case of
// the letters. A box is checked on Enter or Tab (empty or not), and, where the record asks, after every key; a right
// answer moves the typing on, a wrong one stays to be put right (and may move it on), each with the box's sound and the
// record's words; a box no longer right loses its flag again, and a box may have a flag for holding anything at all. A
// character the record does not allow buzzes. Any box may be clicked to type in it, answered or not. The answers typed
// are kept with the game, for each record of each scene, but brought back only while the record's own flag is set;
// otherwise the boxes start empty. A record with no cursor character only shows the answers typed into the quiz of
// another scene. Without a way out, the quiz is over once every box is right (a quiz whose solving scene is its own
// only keeps its flag in step); with one, the way out hands it in when all are right and leaves otherwise. Places
// around the boxes may set flags. (Layout and behavior of game 15, its quiz class.
// The record lengths agree for the game's records.)
// Game 16's (as in the original, the game's one record reading to the byte): the answers
// are kept under a name the record gives, and always brought back; the text is set in one of the interface's fonts by
// name, in a color, at most a number of characters the record gives; the pointer over a box is the record's; the
// places around the boxes are the shared ways out. Otherwise as above, the record's options being the same. Game 17's
// reads the same record but keeps nothing under the name: its boxes start empty each time (quizBoxesStartEmpty).
class FlaggedQuizPuzzle : public Puzzle {
public:
    explicit FlaggedQuizPuzzle(bool keptByName = false) : keptByName_(keptByName) {}
    void read(In& in) override { throw Error("quiz read without an engine"); (void)in; }
    void readWith(In& in, Engine& e) override {
        if (keptByName_) {
            readKeptByName(in, e);
            return;
        }
        font_ = in.u16();
        blinkMs_ = std::max<uint16_t>(in.u16(), 1);
        cursor_ = char(in.u8());
        in.skip(1);
        restoreFlag_ = in.s16();
        const uint8_t a = in.u8(), b = in.u8();
        cycleSolved_ = in.u8() != 0;
        showOnly_ = cursor_ == 0;
        if (showOnly_) {
            sourceScene_ = uint16_t(a | (b << 8));
        } else {
            keepBoxOnWrong_ = a != 0;
            checkEachKey_ = b == 0;
        }
        rightWords_ = e.text(in.name());
        wrongWords_ = e.text(in.name());
        allowed_ = in.name(20);
        boxShape_ = in.u16();  // (game 15: the pointer over a box not being typed in)
        readEnding(in);
        spots_ = readWaysOut(in);
        for (WayOut& w : spots_) w.change.continueSound = true;
        readBoxes(in);
    }
    void readKeptByName(In& in, Engine& e) {
        keptName_ = in.name();
        color_ = 0;
        for (int i = 0; i < 4; ++i) color_ = (color_ << 8) | in.u8();  // (alpha, red, green, blue)
        typeface_ = in.name();
        mostTyped_ = in.u16();
        blinkMs_ = std::max<uint16_t>(in.u16(), 1);
        cursor_ = char(in.u8());
        keepBoxOnWrong_ = in.u8() != 0;
        checkEachKey_ = in.u8() == 0;
        cycleSolved_ = in.u8() != 0;
        showOnly_ = cursor_ == 0;
        rightWords_ = e.text(in.name());
        wrongWords_ = e.text(in.name());
        boxShape_ = in.u16();
        allowed_ = in.name();
        readEnding(in);
        spots_.clear();
        for (const ExitZone& z : readExitZones(in)) {
            WayOut w;
            w.area = z.area;
            w.shape = uint16_t(z.shape);
            w.change = z.outcome.change;
            w.change.continueSound = true;
            w.flag = z.outcome.flag;
            spots_.push_back(w);
        }
        readBoxes(in);
    }
    // (Both layouts:) the sound of a key not allowed, the solved flag, scene and frame, the finished sound and the way
    // out (its area, pointer, scene and flag).
    void readEnding(In& in) {
        badKeySound_.read(in);
        readSceneFrameFlag(in, solved_);
        doneSound_.read(in);
        exit_.area = in.rect();
        exit_.shape = in.u16();
        exit_.change.scene = in.u16();
        exit_.change.continueSound = true;
        exit_.flag.label = in.s16();
        exit_.flag.value = 1;
    }
    // (Both layouts:) the boxes, each with its area, answers, flags and sounds.
    void readBoxes(In& in) {
        boxes_.resize(std::min<size_t>(in.u16() / 2, kMostBoxes));  // (the count is kept doubled)
        for (Box& box : boxes_) {
            box.area = in.rect();
            box.answers.resize(in.u16());
            for (std::string& answer : box.answers) answer = in.name();
            box.rightFlag = in.s16();
            box.filledFlag = in.s16();
            box.rightSound.read(in);
            box.wrongSound.read(in);
        }
    }
    Rect exitArea() const override { return state == State::Run && !showOnly_ ? exit_.area : Rect{}; }
    int32_t exitShape() const override { return exit_.shape != 0 ? exit_.shape : 9; }
    // (Its pointers are numbers of its record's: see Record::partShapeFromData.)
    bool partShapeFromData() const override { return true; }
    int32_t partShape(int32_t x, int32_t y) const override {
        if (state != State::Run || showOnly_ || stage_ != Stage::Typing) return -1;
        for (const WayOut& w : spots_) {
            if (!w.area.empty() && w.area.contains(x, y)) return w.shape != 0 ? int32_t(w.shape) : kHotspotShape;
        }
        // (Game 15: the record's pointer over a box other than the one typed in; none over that one.)
        const bool slotted = !keptByName_ && engine_ && engine_->has(Feature::quizKeptInSlots);
        for (size_t i = 0; i < boxes_.size(); ++i) {
            if (!boxes_[i].area.contains(x, y) || (slotted && i == current_)) continue;
            return keptByName_ || slotted ? int32_t(boxShape_) : kHotspotShape;
        }
        return -1;
    }
    bool tap(Engine& e, int32_t x, int32_t y) override {
        if (state != State::Run || showOnly_ || stage_ != Stage::Typing || boxes_.empty()) return false;
        const bool slotted = !keptByName_ && e.has(Feature::quizKeptInSlots);
        if (!exit_.area.empty() && exit_.area.contains(x, y)) {
            // The way out hands the quiz in once every box is right. (Game 15: handed in, the step ends it, see run.)
            if (slotted && allRight()) {
                handedIn_ = true;
            } else if (allRight()) {
                solvedNow_ = true;
                stage_ = Stage::Done;
                doneStarted_ = false;
            } else {
                leaving_ = true;
                state = State::Trigger;
            }
            return true;
        }
        for (const WayOut& w : spots_) {
            if (w.area.empty() || !w.area.contains(x, y)) continue;
            e.setFlag(w.flag);
            if (w.change.scene != kNoScene) e.changeScene(w.change);
            return true;
        }
        for (size_t i = 0; i < boxes_.size(); ++i) {
            if (!boxes_[i].area.contains(x, y)) continue;
            // (Game 15: the box typed in is not taken by a click; the box left is scored with no filled flag.)
            if (slotted && i == current_) return false;
            if (i != current_) {
                dropCursor(boxes_[current_]);
                check(e, current_, true, !slotted);  // the box left is scored, as one tabbed out of would be
                current_ = i;
                nextBlinkMs_ = 0;
            }
            return true;
        }
        return false;
    }
    void execute(Engine& e) override {
        engine_ = &e;
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            begin(e);
            endingAsked_ = false;
            nextBlinkMs_ = now + blinkMs_;
            state = State::Run;
        }
        if (state == State::Trigger) {
            if (leaving_) {
                flagThenScene(e, exit_);
            } else if (solvedNow_ && !endingAsked_) {
                flagThenScene(e, solved_);
            }
            finish();
            return;
        }
        if (!showOnly_ && !boxes_.empty()) run(e, now);
        for (Box& box : boxes_) draw(e, box);
    }

private:
    enum class Stage { Typing, Done };
    static constexpr size_t kMostBoxes = 30, kMostTyped = 24;
    static constexpr int32_t kHotspotShape = 1;
    static constexpr int kBackspace = 8, kTab = 9, kEnter = 13;
    struct Box {
        Rect area;
        std::vector<std::string> answers;
        int16_t rightFlag = kNoFlag, filledFlag = kNoFlag;
        SpokenSoundBlock rightSound, wrongSound;
        std::string text, shown;
        bool right = false;
        std::shared_ptr<const Surface> surface;
    };

    // (Game 15: the keys its quiz keeps, letters, digits, Backspace, Enter, Tab, the space, the marks listed and the
    // Latin-1 letters listed.)
    static bool passesKeyTest(int k) {
        if ((k >= 'A' && k <= 'Z') || (k >= 'a' && k <= 'z') || (k >= '0' && k <= '9')) return true;
        if (k == kBackspace || k == kEnter || k == kTab || k == ' ') return true;
        static const std::string marks = ".,?!/$()&:;+%=-";
        static const std::string latin1 = "\xE0\xE7\xE8\xE9\xEA\xEB\xF4\xC0\xE2\xEE\xF9\xC4\xE4\xD6\xF6\xDC\xFC\xA1\xBF\xD1\xF1\xC9"
                                          "\xE1\xED\xF3\xFA\xDF\xC7\xFB\x9C\xEF";
        if (k <= 0 || k > 0xFF) return false;
        return marks.find(char(k)) != std::string::npos || latin1.find(char(k)) != std::string::npos;
    }
    std::string withoutCursor(const std::string& text) const {
        return !text.empty() && text.back() == cursor_ ? text.substr(0, text.size() - 1) : text;
    }
    void dropCursor(Box& box) const { box.text = withoutCursor(box.text); }
    std::string key() const { return keptByName_ ? "quiz " + keptName_ : "quiz " + std::to_string(fromScene) + " " + std::to_string(fromIndex); }
    std::string boxKey(const std::string& quiz, size_t i) const { return quiz + " box " + std::to_string(i); }
    bool allRight() const {
        return std::all_of(boxes_.begin(), boxes_.end(), [](const Box& b) { return b.right; });
    }
    void save(Engine& e, size_t i) const {
        if (showOnly_ || noSlot_ || (keptByName_ && e.has(Feature::quizBoxesStartEmpty))) return;
        e.keptText(boxKey(key(), i)) = withoutCursor(boxes_[i].text);
    }
    // (Game 15: the answers live in a table of 25 slots, each kept here as its owner's key under "quiz slot <n>", the
    // answers under the owner's own keys. A quiz's slot is the first one that is its own (a show-only record's: the
    // first whose quiz is in its source scene); else it claims, from slot 24 down, the first that is free or whose
    // owner holds another slot too. With none the game stops with its error; here the quiz runs with no slot and keeps
    // nothing. Slots are emptied only all together, by a new game.)
    static constexpr size_t kQuizSlots = 25;
    static std::string slotKey(size_t n) { return "quiz slot " + std::to_string(n); }
    int findSlot(const Engine& e) const {
        const std::string own = key(), source = "quiz " + std::to_string(sourceScene_) + " ";
        for (size_t n = 0; n < kQuizSlots; ++n) {
            const std::string owner = e.keptTextOf(slotKey(n));
            if (showOnly_ ? owner.rfind(source, 0) == 0 : owner == own) return int(n);
        }
        return -1;
    }
    size_t slotsHeld(const Engine& e, const std::string& owner) const {
        size_t held = 0;
        for (size_t n = 0; n < kQuizSlots; ++n) held += !owner.empty() && e.keptTextOf(slotKey(n)) == owner ? 1 : 0;
        return held;
    }
    // A slot claimed afresh: this quiz's, its answers empty (a former owner holding no other slot loses its own).
    void takeSlot(Engine& e, size_t n) const {
        const std::string was = e.keptTextOf(slotKey(n)), own = key();
        if (!was.empty() && was != own && slotsHeld(e, was) == 1) {
            for (size_t i = 0; i < kQuizSlots; ++i) e.forgetText(boxKey(was, i));
        }
        for (size_t i = 0; i < kQuizSlots; ++i) e.forgetText(boxKey(own, i));
        e.keptText(slotKey(n)) = own;
    }
    bool claimSlot(Engine& e) const {
        for (size_t n = kQuizSlots; n-- > 0;) {
            const std::string owner = e.keptTextOf(slotKey(n));
            if (owner.empty() || slotsHeld(e, owner) > 1) {
                takeSlot(e, n);
                return true;
            }
        }
        e.log("quiz " + std::to_string(fromScene) + " " + std::to_string(fromIndex) + ": every answer slot is taken; it keeps nothing");
        return false;
    }
    // (Game 15: a record restores its answers when its restore flag is set, or, with no restore flag, when it is
    // show-only; each box restored is checked quietly, its filled flag untouched, and typing starts in the first box.
    // Without restoring, its slot is claimed afresh.)
    void beginSlotted(Engine& e) {
        const bool restore = restoreFlag_ != kNoFlag ? e.flag(restoreFlag_, 1) : showOnly_;
        const int slot = findSlot(e);
        if (slot < 0) {
            noSlot_ = !claimSlot(e);
            return;
        }
        if (!restore) {
            takeSlot(e, size_t(slot));
            return;
        }
        const std::string from = e.keptTextOf(slotKey(size_t(slot)));
        for (size_t i = 0; i < boxes_.size(); ++i) boxes_[i].text = e.keptTextOf(boxKey(from, i));
        for (size_t i = 0; i < boxes_.size(); ++i) check(e, i, true, false);
        current_ = 0;
    }
    // (Game 15: the record's teardown sets the right flag of every box whose text is one of its answers. The original
    // writes it for a box with no right flag too, just before its flag table, which is not made here.)
    void droppedWithScene(Engine& e) override {
        if (keptByName_ || !e.has(Feature::quizKeptInSlots) || state == State::Begin) return;
        for (Box& box : boxes_) {
            if (box.rightFlag != kNoFlag && matches(box)) e.setFlag(box.rightFlag, 1);
        }
    }
    // (Game 15, a slip that shipped: after a Backspace the remaining text is first copied to the first answer of the
    // slot whose number is the box's index, whichever quiz holds it, and only then to the box's own place. Seen only
    // when that quiz's answers are brought back.)
    void strayCopy(Engine& e, size_t i) const {
        if (showOnly_ || i >= kQuizSlots) return;
        const std::string owner = e.keptTextOf(slotKey(i));
        if (!owner.empty()) e.keptText(boxKey(owner, 0)) = withoutCursor(boxes_[i].text);
    }
    void begin(Engine& e) {
        for (Box& box : boxes_) {
            box.text.clear();
            box.right = false;
        }
        current_ = 0;
        stage_ = Stage::Typing;
        leaving_ = solvedNow_ = doneStarted_ = false;
        handedIn_ = cursorHidden_ = noSlot_ = false;
        cursorOn_ = true;
        e.setHeldItem(-1);
        if (!keptByName_ && e.has(Feature::quizKeptInSlots)) {
            beginSlotted(e);
            return;
        }
        // (Game 17: the record's name for keeping is read and kept nothing under; the boxes start empty.)
        if (keptByName_ && e.has(Feature::quizBoxesStartEmpty)) return;
        std::string from = key();
        if (showOnly_) {
            // Another scene's quiz, whichever of that scene's records the answers came from.
            from.clear();
            const std::string scene = "quiz " + std::to_string(sourceScene_) + " ";
            for (const auto& [name, text] : e.keptTexts()) {
                if (name.rfind(scene, 0) == 0) {
                    from = name.substr(0, name.find(" box "));
                    break;
                }
            }
            if (from.empty()) return;
        } else if (!keptByName_ && (restoreFlag_ == kNoFlag || !e.flag(restoreFlag_, 1))) {
            // Without its flag, the quiz starts over.
            for (size_t i = 0; i < boxes_.size(); ++i) e.forgetText(boxKey(from, i));
            return;
        }
        for (size_t i = 0; i < boxes_.size(); ++i) {
            const auto it = e.keptTexts().find(boxKey(from, i));
            if (it != e.keptTexts().end()) boxes_[i].text = it->second;
        }
        if (showOnly_) return;
        // Every answer brought back is checked again.
        for (size_t i = 0; i < boxes_.size(); ++i) check(e, i, true);
        for (size_t i = 0; i < boxes_.size(); ++i) {
            if (!boxes_[i].right) {
                current_ = i;
                break;
            }
        }
    }
    bool matches(const Box& box) const {
        const std::string typed = lowered(withoutCursor(box.text));
        for (const std::string& answer : box.answers) {
            if (!answer.empty() && typed == lowered(answer)) return true;
        }
        return false;
    }
    static std::string lowered(std::string s) {
        for (char& c : s) {
            if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
        }
        return s;
    }
    // Scores a box: right sets its flag (unless quietly, as for a box being left), wrong clears it; its filled flag
    // follows its text unless setFilled is false.
    bool check(Engine& e, size_t i, bool quietly, bool setFilled = true) {
        Box& box = boxes_[i];
        const bool right = matches(box);
        if (right) {
            dropCursor(box);
            box.right = true;
            if (!quietly && box.rightFlag != kNoFlag) e.setFlag(box.rightFlag, 1);
            save(e, i);
        } else {
            box.right = false;
            if (box.rightFlag != kNoFlag) e.setFlag(box.rightFlag, 0);
        }
        if (setFilled && box.filledFlag != kNoFlag) e.setFlag(box.filledFlag, withoutCursor(box.text).empty() ? 0 : 1);
        return right;
    }
    void moveOn() {
        for (size_t n = 0; n < boxes_.size(); ++n) {
            current_ = (current_ + 1) % boxes_.size();
            if (cycleSolved_ || !boxes_[current_].right) return;
        }
    }
    void answered(Engine& e, bool right) {
        Box& box = boxes_[current_];
        if (right) {
            box.rightSound.play(e);
            if (!rightWords_.empty() && !box.rightSound.names.empty()) e.showSpoken(rightWords_);
            moveOn();
        } else {
            box.wrongSound.play(e);
            if (!wrongWords_.empty() && !box.wrongSound.names.empty()) e.showSpoken(wrongWords_);
            if (!keepBoxOnWrong_) moveOn();
        }
        // (Game 15: a key leaves the blink's phase alone.)
        if (keptByName_ || !e.has(Feature::quizKeptInSlots)) nextBlinkMs_ = 0;
    }
    void run(Engine& e, uint32_t now) {
        if (stage_ == Stage::Done) {
            if (!doneStarted_) {
                doneStarted_ = true;
                doneSound_.play(e);
                // (Game 17: the quiz ends by its outcome as the other puzzles do: the flag set and the sound begun, the
                // change of scene handed to the scene at once, made once that sound's channel is silent; with no sound
                // begun it is a plain change.)
                if (e.has(Feature::changeWaitsForSound) && solvedNow_ && !leaving_) {
                    e.setFlag(solved_.flag);
                    e.changeSceneAfterSound(solved_.change, doneSound_.waitChannel(e));
                    endingAsked_ = true;
                }
            } else if (!doneSound_.playing(e)) {
                state = State::Trigger;
            }
            return;
        }
        // Without a way out, the quiz keeps its flag in step with the boxes, and is over once all are right (unless it
        // solves into its own scene). (Game 15: with no way out, every box right hands the quiz in, each step; see the
        // step's end below.)
        const bool slotted = !keptByName_ && e.has(Feature::quizKeptInSlots);
        if (slotted) {
            if (exit_.area.empty() && allRight()) handedIn_ = true;
        } else if (exit_.area.empty()) {
            const bool all = allRight();
            if (all != solvedNow_) {
                solvedNow_ = all;
                if (solved_.flag.label != kNoFlag) e.setFlag(solved_.flag.label, all ? solved_.flag.value : 0);
            }
            if (solvedNow_ && solved_.change.scene != e.currentScene().scene) {
                stage_ = Stage::Done;
                return;
            }
        }
        Box& box = boxes_[current_];
        if (takes_.empty() && keptByName_) {
            for (char c = 0x20; c < 0x7F; ++c) takes_.push_back(c);
        } else if (takes_.empty()) {
            for (char c : e.fonts().writable(font_)) takes_.push_back(c);
        }
        e.requestKeyboard(box.area, takes_);
        // (Game 15: a key is kept only when it passes the original's fixed character test and no key is waiting
        // already; the step takes the one waiting key. So of the keys come in since the last step the first that passes
        // is taken and the others are dropped; a key that fails is ignored, with no buzz.)
        int k = -1;
        if (slotted) {
            for (int c = e.takeKey(); c >= 0; c = e.takeKey()) {
                if (k < 0 && passesKeyTest(c)) k = c;
            }
        } else {
            k = e.takeKey();
        }
        if (k >= 0) {
            dropCursor(box);
            if (k == kBackspace) {
                if (!box.text.empty()) box.text.pop_back();
                if (slotted) strayCopy(e, current_);
                save(e, current_);
                if (checkEachKey_ && check(e, current_, false)) answered(e, true);
            } else if (k == kEnter || k == kTab) {
                answered(e, check(e, current_, false));
            } else if (slotted && char(k) != cursor_) {
                // (Game 15: refused, with no buzz, when the text holds 25 characters already or its width in the
                // record's font reaches the box's width less the font's letter spacing and the width of its first glyph
                // ('A' in every font of the game), so the room keeps one more 'A' free; then a key not in the record's
                // own list, when it has one, buzzes and is not added.)
                const bool full = box.text.size() + 2 >= 27 ||
                                  (font_ < e.fonts().count() &&
                                   e.fonts().width(font_, box.text) >= box.area.width() - e.fonts().width(font_, "A"));
                if (!full && !allowed_.empty() && allowed_.find(char(k)) == std::string::npos) {
                    badKeySound_.play(e);
                } else if (!full) {
                    box.text.push_back(char(k));
                    save(e, current_);
                    if (checkEachKey_ && check(e, current_, false)) answered(e, true);
                }
            } else if (!slotted && k >= 0x20 && k < 0x7F && char(k) != cursor_) {
                if (!allowed_.empty() && allowed_.find(char(k)) == std::string::npos) {
                    badKeySound_.play(e);
                } else if (box.text.size() < (keptByName_ ? size_t(mostTyped_) : kMostTyped)) {
                    box.text.push_back(char(k));
                    save(e, current_);
                    if (checkEachKey_ && check(e, current_, false)) answered(e, true);
                }
            }
            // The box still being typed in is scored after every key.
            if (stage_ == Stage::Typing) check(e, current_, true);
            if (slotted) {
                // (Game 15: with no way out and not every box right, the solve flag is set to the opposite of its value
                // and the quiz is no longer handed in; the box shows its text without the cursor until a blink adds it
                // again.)
                if (exit_.area.empty() && !allRight()) {
                    if (solved_.flag.label != kNoFlag) e.setFlag(solved_.flag.label, solved_.flag.value == 0 ? 1 : 0);
                    handedIn_ = false;
                }
                cursorHidden_ = true;
            }
        }
        // (Game 15: the step's end. Handed in, the quiz ends by its solving block unless the solving scene is the scene
        // now showing, when only the solve flag is set, each step, and the record stays.)
        if (slotted && handedIn_) {
            if (solved_.change.scene != e.currentScene().scene) {
                handedIn_ = false;
                solvedNow_ = true;
                stage_ = Stage::Done;
                doneStarted_ = false;
                return;
            }
            e.setFlag(solved_.flag);
        }
        // The blinking cursor, while typing.
        Box& typing = boxes_[current_];
        if (allRight()) {
            dropCursor(typing);
            return;
        }
        if (now >= nextBlinkMs_) {
            cursorOn_ = !cursorOn_;
            nextBlinkMs_ = now + blinkMs_;
            if (cursorOn_) cursorHidden_ = false;
        }
        dropCursor(typing);
        if (cursorOn_ && !cursorHidden_) typing.text.push_back(cursor_);
    }
    void draw(Engine& e, Box& box) {
        if (keptByName_) {
            // (Set left and in the middle of the box, on one line: the interface library's alignment 4, as in game 16.)
            if (box.area.right <= box.area.left || box.text.empty()) return;
            if (!box.surface || box.shown != box.text) {
                // (Games 17 and 18: the quiz's boxes are the library's narrow text; see Typefaces::Narrow.)
                const Typefaces::Narrow narrow(e.panelTypefaces(), e.has(Feature::narrowQuizText));
                box.surface = std::make_shared<const Surface>(e.typesetNamed(box.text, typeface_, box.area.width(), box.area.height(), -1, color_));
                box.shown = box.text;
            }
            e.draw({kPuzzleZ, box.surface, box.surface->bounds(), box.area.left, box.area.top});
            return;
        }
        if (box.area.right <= box.area.left || font_ >= e.fonts().count() || box.text.empty()) return;
        const Fonts& fonts = e.fonts();
        // (Game 15, the only game whose records take this form: written from the box's left, each letter's own bottom
        // row on the box's bottom line, the pen moved by a letter's width and the font's spacing (a character the font
        // lacks: the space's width); clipped only by the screen's right edge.)
        const int32_t tall = std::max(fonts.tallest(font_), 1), width = kScreenWidth - box.area.left;
        if (width <= 0) return;
        if (!box.surface || box.shown != box.text) {
            Surface s(width, tall, 0);
            fonts.draw(s, font_, 0, tall - 1, box.text, s.bounds(), true);
            box.surface = std::make_shared<const Surface>(std::move(s));
            box.shown = box.text;
        }
        e.draw({kPuzzleZ, box.surface, box.surface->bounds(), box.area.left, box.area.bottom - tall});
    }

    bool keptByName_ = false;
    bool endingAsked_ = false;  // (game 17) the ending's change already handed to the scene
    std::string keptName_, typeface_;
    uint32_t color_ = 0xFF000000u;
    uint16_t mostTyped_ = 24, boxShape_ = 0;
    uint16_t font_ = 0, blinkMs_ = 500;
    char cursor_ = '_';
    int16_t restoreFlag_ = kNoFlag;
    bool showOnly_ = false, keepBoxOnWrong_ = false, checkEachKey_ = true, cycleSolved_ = false;
    uint16_t sourceScene_ = 0;
    std::string rightWords_, wrongWords_, allowed_, takes_;
    SpokenSoundBlock badKeySound_, doneSound_;
    SceneAndFlag solved_;
    WayOut exit_;
    std::vector<WayOut> spots_;
    std::vector<Box> boxes_;
    size_t current_ = 0;
    Stage stage_ = Stage::Typing;
    bool leaving_ = false, solvedNow_ = false, doneStarted_ = false, cursorOn_ = true;
    bool handedIn_ = false;      // (game 15) handed in: ended or kept in step at the step's end (see run)
    bool cursorHidden_ = false;  // (game 15) after a key, the cursor waits for a blink that adds it
    bool noSlot_ = false;        // (game 15) no answer slot was free: nothing is kept (see claimSlot)
    uint32_t nextBlinkMs_ = 0;
    Engine* engine_ = nullptr;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/word_puzzles.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    std::string testText(const std::string& name) const override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
#endif
};

// ── the chat (type 188) ──
// As in the original: an instant-message window. The other side opens with its line; the player types up to so many
// letters and digits and presses Enter. A move of three characters (a piece, a file and a rank, from the record's
// three alphabets) turns into one letter by the record's grid (the rank's row, the file's place); the letters so far
// make a word, and the move's letter is said aloud. After a wait drawn between the record's two times (a spinner
// turning on the typing line meanwhile), the other side answers: a scripted word's reply (and its flag set) when the
// word is one of them, else a move of its own by chance; anything unreadable gets one of its puzzled lines, and a
// word grown too long its parting line and the end flag. The puzzle ends once the end flag is set. The cursor blinks
// every half second. Nothing is kept between visits (the record names no key). (The transcript is drawn in the
// record's first typeface number, left aligned, its last lines shown.)
class ChatPuzzle : public Puzzle {
public:
    void read(In& in) override {
        key_ = in.name();
        cursorChar_ = char(in.u8());
        most_ = in.u32();
        refused_.read(in);
        sent_.read(in);
        received_.read(in);
        transcriptArea_ = rectAsWritten(in);
        typingArea_ = rectAsWritten(in);
        font_ = in.u16();
        color_ = in.u16();
        delayLeast_ = in.u32();
        delayMost_ = in.u32();
        spinner_ = in.name();
        spinnerRate_ = std::max<uint32_t>(in.u32(), 1);
        endFlag_ = in.u16();
        playerTag_ = in.name();
        otherTag_ = in.name();
        opening_ = in.name();
        alphabets_ = names(in);
        puzzled_ = names(in);
        voice_.read(in);
        grid_ = names(in);
        longest_ = in.u32();
        parting_ = names(in);
        scripted_.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Scripted& s : scripted_) {
            s.word = in.name();
            s.reply = in.name();
            s.flag = in.u16();
        }
    }
    void execute(Engine& e) override {
        engine_ = &e;
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            transcript_ = e.text(otherTag_) + e.text(opening_);
            typed_.clear();
            word_.clear();
            waiting_ = false;
            blinkMs_ = now;
            pendingFlag_ = 0xFFFF;
            dirty_ = true;
            state = State::Run;
        }
        if (state != State::Run) return;
        e.requestKeyboard(typingArea_, "");
        for (int k = e.takeKey(); k >= 0; k = e.takeKey()) {
            if (waiting_) continue;
            if (k == 8) {
                if (!typed_.empty()) typed_.pop_back();
            } else if (k == 13) {
                submit(e, now);
            } else if (std::isalnum(k) && typed_.size() < most_) {
                typed_.push_back(char(k));
            } else {
                refused_.play(e);
            }
            dirty_ = true;
        }
        if (waiting_) {
            if (now > replyAtMs_) {
                transcript_ += "\n" + e.text(otherTag_) + reply_;
                received_.play(e);
                waiting_ = false;
                if (pendingFlag_ != 0xFFFF) e.setFlag(int16_t(pendingFlag_), 1);
                pendingFlag_ = 0xFFFF;
                typed_.clear();
                dirty_ = true;
            }
            if (endFlag_ != 0xFFFF && e.flag(int16_t(endFlag_), 1)) {
                finish();
                return;
            }
        } else if (now >= blinkMs_ + 500) {
            cursorOn_ = !cursorOn_;
            blinkMs_ = now;
            dirty_ = true;
        }
        draw(e, now);
    }

private:
    struct Scripted {
        std::string word, reply;
        uint16_t flag = 0xFFFF;
    };
    static std::vector<std::string> names(In& in) {
        std::vector<std::string> out(size_t(std::max<int16_t>(in.s16(), 0)));
        for (std::string& n : out) n = in.name();
        return out;
    }
    static std::string upper(std::string s) {
        for (char& c : s) c = char(std::toupper(static_cast<unsigned char>(c)));
        return s;
    }
    std::string alphabet(const Engine& e, size_t i) const { return i < alphabets_.size() ? upper(e.text(alphabets_[i])) : ""; }
    size_t pick(Engine& e, size_t n) const { return n == 0 ? 0 : krol::UniformInt<size_t>(0, n - 1)(e.random()); }
    void submit(Engine& e, uint32_t now) {
        reply_ = replyTo(e, typed_);
        sent_.play(e);
        transcript_ += "\n" + e.text(playerTag_) + typed_;
        typed_.clear();
        waiting_ = true;
        replyAtMs_ = now + delayLeast_ + (delayMost_ > delayLeast_ ? uint32_t(pick(e, delayMost_ - delayLeast_)) : 0);
        sentAtMs_ = now;
    }
    std::string replyTo(Engine& e, const std::string& typed) {
        const std::string t = upper(typed);
        const std::string pieces = alphabet(e, 0), files = alphabet(e, 1), ranks = alphabet(e, 2);
        const size_t file = t.size() == 3 ? files.find(t[1]) : std::string::npos, rank = t.size() == 3 ? ranks.find(t[2]) : std::string::npos;
        if (t.size() != 3 || file == std::string::npos || rank == std::string::npos || pieces.find(t[0]) == std::string::npos) {
            return puzzled_.empty() ? "" : e.text(puzzled_[pick(e, puzzled_.size())]);
        }
        const std::string row = rank < grid_.size() ? e.text(grid_[rank]) : "";
        const char letter = file < row.size() ? row[file] : '?';
        word_.push_back(letter);
        if (word_.size() > longest_) {
            pendingFlag_ = endFlag_;
            return parting_.empty() ? "" : e.text(parting_[pick(e, parting_.size())]);
        }
        if (!voice_.names.empty()) {
            const std::string line = voice_.names[0] + std::string(1, letter);
            playWithWords(e, line, voice_.channel, voice_.loops, voice_.volume);
        }
        for (const Scripted& s : scripted_) {
            if (upper(e.text(s.word)) == upper(word_)) {
                pendingFlag_ = s.flag;
                return e.text(s.reply);
            }
        }
        std::string move;
        for (size_t i = 0; i < 3; ++i) {
            const std::string a = alphabet(e, i);
            if (!a.empty()) move.push_back(a[pick(e, a.size())]);
        }
        return move;
    }
    void draw(Engine& e, uint32_t now) {
        if (dirty_ || !shown_) {
            // (As the original sets its transcript: the game's font 1, the heavier, in color 1, its
            // last lines at the foot.)
            shown_ = std::make_shared<Surface>(e.typesetText(transcript_, 1, transcriptArea_.width(), -1, true, 1));
            dirty_ = false;
        }
        const int32_t h = std::min(shown_->height, transcriptArea_.height());
        if (h > 0) e.draw({kPuzzleLayer10Z, shown_, Rect{0, shown_->height - h, shown_->width, shown_->height}, transcriptArea_.left, transcriptArea_.top + transcriptArea_.height() - h});
        std::string line = typed_;
        if (waiting_) {
            const std::string spin = spinner_.empty() ? "|" : spinner_;
            line = std::string(1, spin[size_t((now - sentAtMs_) * spinnerRate_ / 1000) % spin.size()]);
        } else if (cursorOn_) {
            line += cursorChar_;
        }
        if (line != typingShown_ || !typing_) {
            typing_ = std::make_shared<Surface>(e.typesetText(line.empty() ? " " : line, font_, typingArea_.width(), -1, true, int32_t(color_)));
            typingShown_ = line;
        }
        // (The typed line as the original writes it: the record's font, the heavier, in its color, one line, in the
        // middle of its area's height.)
        const int32_t lineH = std::min(typing_->height, typingArea_.height());
        e.draw({kPuzzleLayer10Z, typing_, Rect{0, 0, typing_->width, lineH}, typingArea_.left, typingArea_.top + (typingArea_.height() - lineH) / 2});
    }
    const Engine* engine_ = nullptr;
    std::string key_;
    char cursorChar_ = '_';
    uint32_t most_ = 3;
    SpokenSoundBlock refused_, sent_, received_, voice_;
    Rect transcriptArea_, typingArea_;
    uint16_t color_ = 0;
    uint32_t font_ = 0;
    uint32_t delayLeast_ = 600, delayMost_ = 1400;
    std::string spinner_;
    uint32_t spinnerRate_ = 10;
    uint16_t endFlag_ = 0xFFFF;
    std::string playerTag_, otherTag_, opening_;
    std::vector<std::string> alphabets_, puzzled_, grid_, parting_;
    uint32_t longest_ = 15;
    std::vector<Scripted> scripted_;
    // As it stands.
    std::string transcript_, typed_, word_, reply_, typingShown_;
    bool waiting_ = false, cursorOn_ = true, dirty_ = true;
    uint32_t blinkMs_ = 0, replyAtMs_ = 0, sentAtMs_ = 0;
    uint16_t pendingFlag_ = 0xFFFF;
    std::shared_ptr<Surface> shown_, typing_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/word_puzzles.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    std::string testText(const std::string& name) const override;
    std::string movesFor(const Engine& e, const std::string& wanted) const;
#endif
};

// Typed answers: a name field and, if the record lists passwords, a password
// field after it. Enter checks the field being typed in against the record's
// answers for it.
//
// This emulates what the original of the first game on this engine
// version does, step for step, including where that is odd:
// - An answer is right if it appears anywhere in what was typed, with the case
//   of unaccented letters ignored.
// - A name field with no answers listed can never be right.
// - Typing stops when the text is 31 characters long, or as wide as the field
//   less 20 pixels.
// - The blinking cursor is a hyphen kept at the end of the text itself, so a
//   typed hyphen at the end is taken for the cursor and lost.
// - In the password field, a password that matches a later answer after failing
//   an earlier one plays the solved sound and then takes the failed outcome.
// The text is written from the field's left with its letters' bottoms on the field's bottom (games 10, 11, 14 and 15;
// the other games' fields keep the line on the field's bottom edge, see drawField).
class PasswordPuzzle : public Puzzle {
public:
    Rect exitArea() const override { return state == State::Run ? exitSpot_ : Rect{}; }
    // (Game 11: the way out sets shape 9 and leaves "lit" as the frame's start gave it,
    // unlit with nothing in hand. With an item in hand the last frame's is kept (Engine::choosePointerKind). Games 14
    // and 15: the way out sets 10, unlit.)
    bool exitLit() const override { return !exitUnlit_; }
    // The earlier forms: kAnswers20, games 4 and 5's, five answers of 20
    // bytes to each list; kOneAnswer20, games 1 to 3's, one name and one password of 20 bytes (games 1 and 2 in their
    // units). Games 1 to 3 want the whole text (case folded), not an answer found within it, and take a
    // letter only while the text is under 12 letters.
    // kRiddle: game 2's riddles (`riddle`): one typed answer to a riddle of the record's list, matched as the password
    // is (an answer found within the typed text, case folded). A table kept with the saved game and across a new game
    // marks each riddle untried, answered wrong or right: a riddle answered wrong is asked again first, else one of the
    // untried at random. Its words go to the text box and its sound plays. Right: once the right ones reach the
    // record's number, the solve sound and the solved outcome (the table started afresh); else the riddle's right sound
    // and outcome (the scene comes back to the record for the next). Wrong: the riddle's wrong sound and outcome.
    // Typing, erasing and Enter each play their sound. The way out (only while typing) plays its sound. Each sound is
    // heard out before its outcome.
    enum Form { kAnswers33, kAnswers20, kOneAnswer20, kRiddle };
    explicit PasswordPuzzle(Form form = kAnswers33) : form_(form) {}
    void read(In& in) override {
        if (form_ == kRiddle) {
            readRiddles(in);
            return;
        }
        font_ = in.u16();
        blinkMs_ = in.u16();
        nameField_ = readField(in);
        passwordField_ = readField(in);
        in.skip(16);  // the area covering both fields
        exact_ = form_ == kOneAnswer20;
        if (form_ == kOneAnswer20) {
            for (std::vector<std::string>* list : {&names_, &passwords_}) {
                std::string answer = in.name(20);
                if (!answer.empty()) list->push_back(std::move(answer));
            }
        } else {
            readAnswers(in, names_, form_ == kAnswers20 ? 20 : kFieldSize);
            readAnswers(in, passwords_, form_ == kAnswers20 ? 20 : kFieldSize);
        }
        solved_.read(in);
        solveSound_.readNormal(in);
        failed_.read(in);
        failSound_.readNormal(in);
        exit_.read(in);
        exitSpot_ = in.rect();
    }

    bool tap(Engine&, int32_t x, int32_t y) override {
        // Leaving is possible until the answer has been accepted, even while the "wrong" sound plays.
        if (state != State::Run || solvedFlag_ || !exitSpot_.contains(x, y)) return false;
        if (form_ == kRiddle) {
            if (stage_ != Stage::Name) return true;
            ending_ = exit_;
            endingSound_ = exitSound_;
            riddleEnding_ = true;
            stage_ = Stage::Solved;
            return true;
        }
        leaving_ = true;
        state = State::Trigger;
        return true;
    }


    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        exitUnlit_ = e.has(Feature::passwordExitUnlit);
        fewKeys_ = e.has(Feature::passwordFewKeys);
        if (state == State::Begin) {
            name_.clear();
            password_.clear();
            stage_ = Stage::Name;
            failedFlag_ = solvedFlag_ = leaving_ = riddleEnding_ = false;
            cursorOn_ = true;
            nextBlinkMs_ = now + blinkMs_;
            state = State::Run;
            if (form_ == kRiddle) askRiddle(e);
            draw(e);
            return;
        }
        if (state == State::Trigger) {
            if (riddleEnding_) ending_.apply(e);
            else if (leaving_) exit_.apply(e);
            else if (failedFlag_) failed_.apply(e);
            else solved_.apply(e);
            finish();
            return;
        }
        switch (stage_) {
            case Stage::Name:
            case Stage::Password: {
                const bool inName = stage_ == Stage::Name;
                std::string& text = inName ? name_ : password_;
                const Rect& field = inName ? nameField_ : passwordField_;
                // What may be typed: what the original takes, of what the field's font can write.
                if (takes_.empty()) {
                    for (char c : e.fonts().writable(font_)) {
                        if (accepted(uint8_t(c))) takes_.push_back(c);
                    }
                }
                e.requestKeyboard(field, takes_);
                int key = e.takeKey();
                if (key >= 0 && !accepted(uint8_t(key))) key = -1;
                if (key >= 0) {
                    if (!text.empty() && text.back() == kCursor) text.pop_back();
                    // (Game 2's riddle: erasing and Enter do nothing on an empty text; a letter is taken while the text
                    // is under 15 letters and narrower than the field less its margin; each taken key's sound plays
                    // unless its channel is still playing.)
                    const auto riddleSound = [&](size_t which) {
                        if (form_ == kRiddle && !e.soundPlaying(typeSounds_[which].channel)) typeSounds_[which].play(e);
                    };
                    if (key == kBackspace) {
                        if (!text.empty()) {
                            text.pop_back();
                            riddleSound(1);
                        }
                    } else if (key == kEnter) {
                        if (form_ != kRiddle) {
                            check(inName, text);
                        } else if (!text.empty()) {
                            riddleSound(2);
                            checkRiddle(e, text);
                        }
                    } else if ((exact_ ? text.size() < 12 : form_ == kRiddle ? text.size() + 2 < 17 : text.size() + 2 < kFieldSize) &&
                               e.fonts().width(font_, text) < field.right - field.left - kWidthMargin) {
                        text.push_back(char(key));
                        riddleSound(0);
                    }
                }
                const bool blinks = inName ? !failedFlag_ && stage_ != Stage::Password : !failedFlag_ && !solvedFlag_;
                if (blinks) blink(text, now);
                break;
            }
            case Stage::Solved:
            case Stage::Failed: {
                const SoundRef& sound = riddleEnding_ ? endingSound_ : stage_ == Stage::Solved ? solveSound_ : failSound_;
                if (sound.name == "NO SOUND") {
                    state = State::Trigger;
                } else {
                    sound.play(e);
                    stage_ = stage_ == Stage::Solved ? Stage::SolvedSound : Stage::FailedSound;
                }
                break;
            }
            case Stage::SolvedSound:
            case Stage::FailedSound: {
                const SoundRef& sound = riddleEnding_ ? endingSound_ : stage_ == Stage::SolvedSound ? solveSound_ : failSound_;
                if (!e.soundPlaying(sound.channel)) {
                    e.stopSound(sound.channel);
                    state = State::Trigger;
                }
                break;
            }
        }
        draw(e);
    }


private:
    enum class Stage { Name, Password, Failed, SolvedSound, FailedSound, Solved };
    static constexpr size_t kMostAnswers = 5;
    static constexpr size_t kFieldSize = 33;   // a text field in the record, and the typed text's own limit
    static constexpr int32_t kWidthMargin = 20;
    static constexpr char kCursor = '-';
    static constexpr int kBackspace = 8, kEnter = 13;
    static constexpr int32_t kPuzzleZ = 100;

    // Field edges as stored: right and bottom are the last pixel inside.
    static Rect readField(In& in) {
        Rect r;
        r.left = in.s32();
        r.top = in.s32();
        r.right = in.s32();
        r.bottom = in.s32();
        return r;
    }

    static void readAnswers(In& in, std::vector<std::string>& out, size_t size) {
        const size_t count = std::min<size_t>(in.u16(), kMostAnswers);
        for (size_t i = 0; i < kMostAnswers; ++i) {
            std::string answer = in.name(size);
            if (i < count) out.push_back(std::move(answer));
        }
    }

    std::string takes_;  // what the keyboard is asked for, worked out once
    Form form_ = kAnswers33;
    bool exact_ = false, fewKeys_ = false;

    // (kRiddle) The record: the viewport and text-box fonts, the blink, the entry field, the type, erase and Enter
    // sounds, the solved outcome and sound, the way out's outcome and sound and area, the right answers needed, the
    // first riddle's number in the table, then the riddles (words 128, sound, 8 answers of 20, the wrong outcome and
    // sound, the right outcome and sound).
    struct Riddle {
        std::string text;
        SoundRef sound, wrongSound, rightSound;
        std::array<std::string, 8> answers;
        Outcome wrong, right;
    };
    void readRiddles(In& in) {
        font_ = in.u16();
        boxFont_ = in.u16();  // the font the riddle's words are written in on the text box
        blinkMs_ = in.u16();
        nameField_ = readField(in);
        for (SoundRef& s : typeSounds_) s.readNormal(in);
        solved_.read(in);
        solveSound_.readNormal(in);
        exit_.read(in);
        exitSound_.readNormal(in);
        exitSpot_ = in.rect();
        needed_ = in.u16();
        firstRiddle_ = in.u16();
        riddles_.resize(in.u16());
        for (Riddle& r : riddles_) {
            r.text = in.name(128);
            r.sound.readNormal(in);
            for (std::string& a : r.answers) a = in.name(20);
            r.wrong.read(in);
            r.wrongSound.readNormal(in);
            r.right.read(in);
            r.rightSound.readNormal(in);
        }
    }
    // (In game 2: one table of 45 marks, by the riddle's number in it (the record's first plus its place), each
    // untried, answered wrong or right, filled with "untried" when its "set" mark is clear; both are in the game state
    // the saved game keeps, and a new game leaves them as they are (Engine::newGame keeps "riddle table"). Here: u, w
    // and r in a kept text, empty while the table is not set.)
    static constexpr size_t kRiddleTable = 45;
    char& riddleMark(Engine& e, size_t i) const {
        std::string& table = e.keptText("riddle table");
        if (table.size() != kRiddleTable) table.assign(kRiddleTable, 'u');
        static char none = 'u';
        const size_t at = size_t(firstRiddle_) + i;
        return at < kRiddleTable ? table[at] : (none = 'u');
    }
    // The riddle asked: the first answered wrong before, else one of the untried at random.
    void askRiddle(Engine& e) {
        asked_ = -1;
        std::vector<size_t> untried;
        for (size_t i = 0; i < riddles_.size() && asked_ < 0; ++i) {
            const char mark = riddleMark(e, i);
            if (mark == 'w') asked_ = int(i);
            if (mark == 'u') untried.push_back(i);
        }
        if (asked_ < 0 && !untried.empty()) asked_ = int(untried[size_t(krol::UniformInt<size_t>(0, untried.size() - 1)(e.random()))]);
        if (asked_ < 0) {
            // (The original ends with an error here; with game 2's one record, three riddles of which three must be
            // right, it is never reached: the third right answer solves it and clears the table.)
            e.log("riddle: no riddle left to ask");
            return;
        }
        const Riddle& r = riddles_[size_t(asked_)];
        // (In game 2: written on the text box by its other records' writer in the record's font, whatever the captions;
        // see Engine::writeFramePlainText.)
        if (!e.writeFramePlainText(r.text, int32_t(boxFont_))) e.showCaption(r.text, true);
        r.sound.play(e);
    }
    void checkRiddle(Engine& e, const std::string& typed) {
        if (asked_ < 0) return;
        const Riddle& r = riddles_[size_t(asked_)];
        const std::string wanted = folded(typed);
        bool right = false;
        for (const std::string& a : r.answers) right = right || (!a.empty() && wanted.find(folded(a)) != std::string::npos);
        riddleMark(e, size_t(asked_)) = right ? 'r' : 'w';
        size_t rightCount = 0;
        for (size_t i = 0; i < riddles_.size(); ++i) rightCount += riddleMark(e, i) == 'r' ? 1 : 0;
        riddleEnding_ = true;
        stage_ = Stage::Solved;
        if (right && rightCount >= needed_) {
            solvedFlag_ = true;
            e.keptText("riddle table").clear();  // (the "set" mark cleared: the whole table starts afresh)
            ending_ = solved_;
            endingSound_ = solveSound_;
        } else {
            ending_ = right ? r.right : r.wrong;
            endingSound_ = right ? r.rightSound : r.wrongSound;
        }
    }
    std::array<SoundRef, 3> typeSounds_;
    SoundRef exitSound_, endingSound_;
    Outcome ending_;
    std::vector<Riddle> riddles_;
    uint16_t needed_ = 0, firstRiddle_ = 0, boxFont_ = 0;
    int asked_ = -1;
    bool riddleEnding_ = false;

    // The characters the original takes from the keyboard. (Games 6 to 9: letters, digits, space, backspace and Enter
    // only.)
    // (Game 2's riddle: the same few keys.)
    bool accepted(uint8_t c) const {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) return true;
        if (fewKeys_ || form_ == kRiddle) return c == ' ' || c == 8 || c == 13;
        return keyboardTakes(c);
    }

    static std::string folded(std::string s) {
        for (char& c : s) {
            if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
        }
        return s;
    }

    void check(bool inName, const std::string& typed) {
        const std::string wanted = folded(typed);
        bool found = false;
        if (inName) {
            for (const std::string& answer : names_) {
                if (exact_ ? wanted != folded(answer) : wanted.find(folded(answer)) == std::string::npos) continue;
                found = true;
                if (passwords_.empty()) {
                    solvedFlag_ = true;
                    stage_ = Stage::Solved;
                } else {
                    stage_ = Stage::Password;
                }
                break;
            }
            if (!found) {
                failedFlag_ = true;
                stage_ = Stage::Failed;
            }
            return;
        }
        for (const std::string& answer : passwords_) {
            if (exact_ ? wanted == folded(answer) : wanted.find(folded(answer)) != std::string::npos) {
                solvedFlag_ = true;
                stage_ = Stage::Solved;
                break;
            }
            // Each answer that does not match marks the attempt failed, and a later match does not unmark it.
            failedFlag_ = true;
            stage_ = Stage::Failed;
        }
    }

    // Puts the cursor at the end of the text or takes it off, and switches between the two on time.
    void blink(std::string& text, uint32_t now) {
        if (cursorOn_) {
            if (text.empty() || text.back() != kCursor) text.push_back(kCursor);
        } else if (!text.empty() && text.back() == kCursor) {
            text.pop_back();
        }
        if (now >= nextBlinkMs_) {
            cursorOn_ = !cursorOn_;
            nextBlinkMs_ = now + blinkMs_;
        }
    }

    void draw(Engine& e) {
        drawField(e, nameField_, name_, nameShown_, nameSurface_);
        drawField(e, passwordField_, password_, passwordShown_, passwordSurface_);
    }

    void drawField(Engine& e, const Rect& field, const std::string& text, std::string& shown,
                   std::shared_ptr<const Surface>& surface) {
        if (field.right <= field.left) return;
        const Fonts& fonts = e.fonts();
        const Fonts::SecondDrawing secondDrawing(fonts);  // (games 3 to 5: the puzzle's fields' own drawing)
        // (Games 10, 11, 14 and 15: the text is written from the field's left, each letter's own
        // bottom row on the field's bottom row as the record gives it.)
        if (e.has(Feature::passwordTextFromLeft)) {
            const int32_t tall = std::max(fonts.tallest(font_), 1);
            if (!surface || shown != text) {
                Surface s(field.right - field.left + 1, tall, 0);
                fonts.draw(s, font_, 0, tall - 1, text, s.bounds(), true);
                surface = std::make_shared<const Surface>(std::move(s));
                shown = text;
            }
            // (the field is raw)
            e.draw({kPuzzleZ, surface, surface->bounds(), field.left, field.bottom - (tall - 1)});
            return;
        }
        const int32_t height = std::max((fonts.letterHeight(font_) + 3), 1);
        if (!surface || shown != text) {
            Surface s(field.right - field.left + 1, height, 0);
            fonts.draw(s, font_, 0, 0, text, s.bounds());
            surface = std::make_shared<const Surface>(std::move(s));
            shown = text;
        }
        // The line of text sits on the bottom edge of its field.
        e.draw({kPuzzleZ, surface, surface->bounds(), field.left, field.bottom + 1 - height});
    }

    uint16_t font_ = 0, blinkMs_ = 500;
    Rect nameField_, passwordField_, exitSpot_;
    std::vector<std::string> names_, passwords_;
    Outcome solved_, failed_, exit_;
    SoundRef solveSound_, failSound_;

    std::string name_, password_, nameShown_, passwordShown_;
    std::shared_ptr<const Surface> nameSurface_, passwordSurface_;
    Stage stage_ = Stage::Name;
    bool failedFlag_ = false, solvedFlag_ = false, leaving_ = false, cursorOn_ = true;
    bool exitUnlit_ = false;
    uint32_t nextBlinkMs_ = 0;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/word_puzzles.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
    std::string testText(const std::string& name) const override;
#endif
};

// A typing test against the clock. Balloons carrying a character appear at
// places on the screen; typing a balloon's character pops it. Each balloon
// drifts off after its own time. When the time is up, the rate of popping is
// compared with a target.
//
// - The score is pops, divided by the record's divisor times the seconds
//   gone, times 60, cut to a whole number. It is worked out once a second has
//   passed and something has been popped.
// - The target is the record's, unless the record scales it: then it is that
//   percentage of the score from the last time the test was taken (kept until
//   a new game or a load), with a floor.
// - Unless the record asks for exact case, a typed letter pops a balloon with
//   the same letter in either case. Any other key the keyboard hands over that
//   no balloon carries gets the wrong-key sound.
// - A popped balloon stays as a burst for a second. Whenever balloons go, up to
//   two new ones come, keeping the number within the record's limits.
// - Balloons that drift off at the same moment are followed by a single top-up.
// - If so many balloons drift off at once that even two new ones would leave too
//   few, the count is set to the fewest allowed, and the number of new balloons is
//   one never set: it takes the unset-number sentinel (DD-031), so every free place
//   gets a balloon.
// - The first balloons of a test draw their characters from the range the test
//   before set. In the program's first test that range runs from the lowest
//   allowed character as far again above it: up to 0x81 from the capitals, up to
//   0x5F from the digits (so, with digits, no small letters at first).
// - Clicking the record's exit area ends the test at once as not passed.
// - The time shows 00:00 until the test's first moment.
// The balloon letters are drawn in font 10, whatever the record.
class TypingPuzzle : public Puzzle {
public:
    int32_t exitShape() const override { return exitShape_; }
    Rect exitArea() const override { return state == State::Run ? exitSpot_ : Rect{}; }
    void read(In& in) override {
        image_ = in.name();
        const uint16_t pictures = in.u16();
        std::array<Rect, kMost> rects{};
        for (Rect& r : rects) r = in.rect();
        pictures_.assign(rects.begin(), rects.begin() + std::min<size_t>(pictures, kMost));
        burst_ = in.rect();
        const uint16_t places = in.u16();
        for (Rect& r : rects) r = in.rect();
        places_.assign(rects.begin(), rects.begin() + std::min<size_t>(places, kMost));
        for (Rect& r : scoreDigits_) r = in.rect();
        for (Rect& r : timeDigits_) r = in.rect();
        colon_ = in.rect();
        scoreX_ = in.s32();
        scoreY_ = in.s32();
        timeX_ = in.s32();
        timeY_ = in.s32();
        scoreGap_ = in.s32();
        timeGap_ = in.s32();
        message_ = in.rect();
        messageMs_ = in.u32();
        exactCase_ = in.u8() != 0;
        digits_ = in.u8() != 0;
        wideKeyboard_ = in.u8() != 0;
        for (uint8_t& c : extra_) c = in.u8();
        lifeLeast_ = in.u16();
        lifeMost_ = in.u16();
        fewest_ = in.u16();
        most_ = in.u16();
        limitSeconds_ = in.u16();
        divisor_ = in.u16();
        nearlyScore_ = in.u16();
        target_ = in.u16();
        targetPercent_ = in.u16();
        targetFloor_ = in.u16();
        popSound_.readNormal(in);
        wrongSound_.readNormal(in);
        goneSound_.readNormal(in);
        passed_ = readSceneChange(in);
        in.skip(2);
        passedFlag_ = in.s16();
        passSound_.readNormal(in);
        notPassed_ = readSceneChange(in);
        in.skip(2);
        nearlyFlag_ = in.s16();
        failedFlag_ = in.s16();
        exitShape_ = in.u16();  // the pointer shape over the exit area
        exitSpot_ = in.rect();
    }

    bool tap(Engine&, int32_t x, int32_t y) override {
        if (state != State::Run || stage_ != Stage::Playing || !exitSpot_.contains(x, y)) return false;
        state = State::Trigger;
        return true;
    }


    void execute(Engine& e) override {
        const uint32_t now = e.totalTimeMs();
        if (state == State::Begin) {
            picture_ = e.resources().image(image_);
            score_ = pops_ = 0;
            hasPassed_ = isNearly_ = false;
            const int32_t last = e.remembered(kLastScore);
            aim_ = target_;
            if (targetPercent_ > 0 && last > 0) {
                aim_ = last * targetPercent_ / 100;
                if (aim_ <= targetFloor_) aim_ = targetFloor_;
            }
            startMs_ = now;
            elapsedMs_ = 0;
            shownMinutes_ = shownSeconds_ = 0;
            stage_ = Stage::Playing;
            balloons_.assign(kMost, Balloon{});
            count_ = roll(e, fewest_, most_);
            // The first balloons draw their characters from the range the test before set (0, as the program
            // starts); the record's own range is set only after them.
            widestChar_ = e.remembered(kWidest);
            for (int32_t i = 0; i < count_ && size_t(i) < balloons_.size(); ++i) launch(e, balloons_[size_t(i)], now);
            widestChar_ = wideKeyboard_ ? 0x100 : extra_[0] != 0 ? 0x7f : 0x7b;
            e.remembered(kWidest) = widestChar_;
            state = State::Run;
            draw(e, now);
            return;
        }
        if (state == State::Trigger) {
            e.stopSound(popSound_.channel);
            e.stopSound(wrongSound_.channel);
            e.stopSound(goneSound_.channel);
            if (hasPassed_) {
                e.stopSound(passSound_.channel);
                e.changeScene(passed_);
                e.setFlag(passedFlag_, 1);
            } else {
                e.changeScene(notPassed_);
                if (isNearly_ && nearlyFlag_ != kNoFlag) e.setFlag(nearlyFlag_, 1);
                else e.setFlag(failedFlag_, 1);
            }
            finish();
            return;
        }
        switch (stage_) {
            case Stage::Playing: {
                Rect all{0, 0, e.boot().viewport.width(), e.boot().viewport.height()};
                if (takes_.empty()) {
                    for (int c = 32; c < 256; ++c) {
                        if (keyboardTakes(uint8_t(c))) takes_.push_back(char(c));
                    }
                }
                e.requestKeyboard(all, takes_);
                elapsedMs_ = now - startMs_;
                showTimeLeft();
                drift(e, now);
                // Every key the keyboard hands over is tried on the balloons; one no balloon carries (a mark, a
                // digit without digits, Backspace, Enter) gets the wrong-key sound.
                int key = e.takeKey();
                if (key >= 0 && !keyboardTakes(uint8_t(key))) key = -1;
                if (key >= 0) typed(e, uint8_t(key), now);
                const int32_t seconds = int32_t(elapsedMs_ / 1000);
                if (seconds > 0 && pops_ != 0) {
                    const float per = float(int32_t(divisor_)) * float(seconds);
                    score_ = int16_t(int32_t(float(pops_) / per * 60.0f));
                }
                if (seconds >= limitSeconds_) stage_ = Stage::TimeUp;
                break;
            }
            case Stage::TimeUp:
                messageUntilMs_ = now + messageMs_;
                stage_ = Stage::Message;
                if (score_ >= aim_) {
                    hasPassed_ = true;
                    if (passSound_.name != "NO SOUND") passSound_.play(e);
                } else if (score_ >= nearlyScore_) {
                    isNearly_ = true;
                }
                break;
            case Stage::Message:
                if (now >= messageUntilMs_) {
                    e.remembered(kLastScore) = score_;
                    state = State::Trigger;
                }
                break;
        }
        draw(e, now);
    }



private:
    enum class Stage { Playing, TimeUp, Message };
    struct Balloon {
        enum State { kNone, kFloating, kBurst, kGone } state = kNone;
        Rect picture, place;
        uint8_t character = 0;
        uint32_t sinceMs = 0, burstUntilMs = 0;
        uint16_t lifeSeconds = 0;
    };
    static constexpr size_t kMost = 20;
    static constexpr size_t kLetterFont = 10;
    static constexpr int32_t kPuzzleZ = 100;
    static constexpr const char* kLastScore = "typing score";
    static constexpr const char* kWidest = "typing widest character";  // kept while the program runs
    // A number of balloons kept in 16 bits and never set: the largest such number, as leftover::kIndex is the
    // largest 32-bit one (DD-031).
    static constexpr int32_t kUnsetNumber = INT16_MAX;

    static int32_t roll(Engine& e, int32_t least, int32_t most) {
        return most <= least ? least : krol::UniformInt<int32_t>(least, most)(e.random());
    }

    std::string takes_;  // what the keyboard is asked for, worked out once

    bool accepted(uint8_t c) const {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) return true;
        if (digits_ && c >= '0' && c <= '9') return true;
        if (extra_[0] == 0) return false;
        return std::find(extra_.begin(), extra_.end(), c) != extra_.end();
    }

    void launch(Engine& e, Balloon& b, uint32_t now) {
        // A place no balloon is at, burst and departing ones included.
        for (;;) {
            const Rect& place = places_[size_t(roll(e, 0, int32_t(places_.size()) - 1))];
            bool taken = false;
            for (const Balloon& other : balloons_) {
                taken = taken || (other.state != Balloon::kNone && other.place.left == place.left && other.place.top == place.top);
            }
            if (taken) continue;
            b.place = place;
            break;
        }
        b.picture = pictures_.empty() ? Rect{} : pictures_[size_t(roll(e, 0, int32_t(pictures_.size()) - 1))];
        b.state = Balloon::kFloating;
        // A character is the lowest allowed (the digits' or the capitals' first) plus a random number below the
        // distance to the widest; a widest below the lowest still gives that many characters upward from it.
        const int32_t from = digits_ ? 0x30 : 0x41;
        const int32_t span = std::abs(widestChar_ - from);
        do {
            b.character = uint8_t(roll(e, from, from + span - 1));
        } while (!accepted(b.character));
        b.sinceMs = now;
        b.lifeSeconds = uint16_t(roll(e, lifeLeast_, lifeMost_));
    }

    // Brings in up to `most` new balloons, keeping the number within the record's limits.
    void topUp(Engine& e, int32_t most, uint32_t now) {
        int32_t add;
        if (count_ + most < fewest_) {
            // The count is set to the fewest allowed, but the number of new balloons is never set: it takes the
            // unset-number sentinel (DD-031), so a balloon comes at every free place.
            count_ = fewest_;
            add = kUnsetNumber;
        } else {
            do {
                add = roll(e, 0, most);
            } while (count_ + add < fewest_ || count_ + add > most_);
            count_ += add;
        }
        for (size_t i = 0; i < places_.size() && add > 0; ++i) {
            if (balloons_[i].state != Balloon::kNone) continue;
            launch(e, balloons_[i], now);
            --add;
        }
    }

    void drift(Engine& e, uint32_t now) {
        int32_t gone = 0;
        for (size_t i = 0; i < places_.size(); ++i) {
            Balloon& b = balloons_[i];
            if (b.state != Balloon::kFloating || (now - b.sinceMs) / 1000 <= b.lifeSeconds) continue;
            b.state = Balloon::kGone;
            --count_;
            ++gone;
        }
        if (gone > 0) {
            if (goneSound_.name != "NO SOUND") goneSound_.play(e);
            topUp(e, 2, now);
        }
    }

    void typed(Engine& e, uint8_t typedKey, uint32_t now) {
        // The key is compared as a signed character: one above 127 is below zero, so it matches no balloon and is
        // never shifted to the other case.
        int key = int8_t(typedKey);
        for (size_t i = 0; i < places_.size(); ++i) {
            Balloon& b = balloons_[i];
            // Without exact case, the typed letter takes the case of a balloon it would otherwise miss.
            if (!exactCase_ && b.character != key && key >= 'A') {
                if (b.character >= 'a' && b.character == key + 0x20) key = int8_t(uint8_t(key + 0x20));
                else if (key >= 'a' && b.character == key - 0x20) key = int8_t(uint8_t(key - 0x20));
            }
            if (b.state != Balloon::kFloating || b.character != key) continue;
            b.state = Balloon::kBurst;
            ++pops_;
            if (popSound_.name != "NO SOUND") popSound_.play(e);
            b.burstUntilMs = now + 1000;
            return;
        }
        if (wrongSound_.name != "NO SOUND") wrongSound_.play(e);
    }

    // Digits side by side from (x, y), each followed by the gap. Returns where the next would go.
    int32_t number(Engine& e, const std::string& text, const std::array<Rect, 10>& digits, int32_t x, int32_t y, int32_t gap) {
        for (char c : text) {
            if (c < '0' || c > '9') continue;
            const Rect& d = digits[size_t(c - '0')];
            e.draw({kPuzzleZ + 1, picture_, d, x, y});
            x += d.width() + gap;
        }
        return x;
    }

    void draw(Engine& e, uint32_t now) {
        if (!picture_) return;
        if (stage_ == Stage::Playing) {
            for (size_t i = 0; i < places_.size(); ++i) {
                Balloon& b = balloons_[i];
                if (b.state == Balloon::kFloating) {
                    e.draw({kPuzzleZ, picture_, b.picture, b.place.left, b.place.top});
                    drawLetter(e, b);
                } else if (b.state == Balloon::kBurst) {
                    e.draw({kPuzzleZ, picture_, burst_, b.place.left, b.place.top});
                    if (now >= b.burstUntilMs) {
                        b.state = Balloon::kGone;
                        --count_;
                        topUp(e, 2, now);
                    }
                } else if (b.state == Balloon::kGone) {
                    b.state = Balloon::kNone;  // its place is free from the next frame on
                }
            }
        } else {
            // In the middle of the view: half the view's span less half the message's, each halved on its own.
            const Rect& view = e.boot().viewport;
            e.draw({kPuzzleZ, picture_, message_, (view.width() - 1) / 2 - (message_.width() - 1) / 2,
                    (view.height() - 1) / 2 - (message_.height() - 1) / 2});
        }
        number(e, std::to_string(std::max<int32_t>(score_, 0)), scoreDigits_, scoreX_, scoreY_, scoreGap_);
        // Time left as minutes and seconds, two digits each, with the colon set half way up a digit.
        char two[8];
        std::snprintf(two, sizeof two, "%02d", int(shownMinutes_));
        int32_t x = number(e, two, timeDigits_, timeX_, timeY_, timeGap_);
        e.draw({kPuzzleZ + 1, picture_, colon_, x, timeY_ + (timeDigits_[0].height() - colon_.height()) / 2});
        x += colon_.width() + timeGap_;
        std::snprintf(two, sizeof two, "%02d", int(shownSeconds_));
        number(e, two, timeDigits_, x, timeY_, timeGap_);
    }

    // The time left, worked out while the test runs only: until its first moment it shows 00:00, and once the
    // time is up it stays as last shown.
    void showTimeLeft() {
        const int32_t left = int32_t(limitSeconds_) - int32_t(elapsedMs_ / 1000);
        int32_t minutes = std::min(left / 60, 59);
        int32_t seconds = std::min(left - minutes * 60, 59);
        shownMinutes_ = std::max(minutes, 0);
        shownSeconds_ = std::max(seconds, 0);
    }

    void drawLetter(Engine& e, Balloon& b) {
        const std::string text(1, char(b.character));
        auto it = letters_.find(b.character);
        if (it == letters_.end()) {
            // The letter is drawn with its own bottom row on the picture's last row.
            const Fonts& fonts = e.fonts();
            Surface s(std::max(fonts.width(kLetterFont, text), 1), std::max(fonts.letterHeight(kLetterFont) * 2 + 4, 1), 0);
            fonts.draw(s, kLetterFont, 0, s.height - 1, text, s.bounds(), true);
            it = letters_.emplace(b.character, std::make_shared<const Surface>(std::move(s))).first;
        }
        // The letter's left edge lies 8 left of the balloon's middle, and its bottom row 6 below the middle.
        const int32_t right = b.place.right - 1, bottom = b.place.bottom - 1;
        const int32_t x = right - (right - b.place.left) / 2 - 8;
        const int32_t y = bottom - (bottom - b.place.top) / 2 + 6;
        e.draw({kPuzzleZ + 1, it->second, it->second->bounds(), x, y - (it->second->height - 1)});
    }

    std::string image_;
    std::vector<Rect> pictures_, places_;
    Rect burst_, colon_, message_, exitSpot_;
    std::array<Rect, 10> scoreDigits_{}, timeDigits_{};
    int32_t scoreX_ = 0, scoreY_ = 0, timeX_ = 0, timeY_ = 0, scoreGap_ = 0, timeGap_ = 0;
    uint32_t messageMs_ = 0;
    bool exactCase_ = false, digits_ = false, wideKeyboard_ = false;
    std::array<uint8_t, 30> extra_{};
    uint16_t lifeLeast_ = 0, lifeMost_ = 0, fewest_ = 0, most_ = 0, limitSeconds_ = 0, divisor_ = 1;
    uint16_t nearlyScore_ = 0, target_ = 0, targetPercent_ = 0, targetFloor_ = 0;
    SoundRef popSound_, wrongSound_, goneSound_, passSound_;
    SceneChange passed_, notPassed_;
    int16_t passedFlag_ = kNoFlag, nearlyFlag_ = kNoFlag, failedFlag_ = kNoFlag;

    std::shared_ptr<const Surface> picture_;
    std::map<uint8_t, std::shared_ptr<const Surface>> letters_;
    std::vector<Balloon> balloons_;
    Stage stage_ = Stage::Playing;
    int32_t count_ = 0, pops_ = 0, score_ = 0, aim_ = 0, widestChar_ = 0;
    bool hasPassed_ = false, isNearly_ = false;
    uint32_t startMs_ = 0, elapsedMs_ = 0, messageUntilMs_ = 0;
    int32_t shownMinutes_ = 0, shownSeconds_ = 0;
    uint16_t exitShape_ = 9;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (puzzles/word_puzzles.inc).
    void facts(std::vector<Fact>& out) const override;
    bool testSolve(Engine& e) override;
    std::string testText(const std::string& name) const override;
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override;
#endif
};

}  // namespace

void detail::addWordPuzzles(std::map<std::string, Maker>& to) {
    to.insert({
        {"quiz", made<QuizPuzzle>},
        {"quiz:fixed-boxes/index-table", made<QuizPuzzle, 8>},
        {"quiz/index-table", made<QuizPuzzle, 9>},
        {"word-find", made<WordFindPuzzle>},
        {"decoder", made<DecoderPuzzle>},
        {"hangman", made<HangmanPuzzle>},
        {"letter-grid", made<LetterGridPuzzle>},
        {"quiz/two-characters", made<FlaggedQuizPuzzle>},
        {"quiz/interface-panels", made<FlaggedQuizPuzzle, true>},
        {"chat", made<ChatPuzzle>},
        {"password", made<PasswordPuzzle>},
        {"password:answer-lists/title-strings", made<PasswordPuzzle, PasswordPuzzle::kAnswers20>},
        {"password/title-strings", made<PasswordPuzzle, PasswordPuzzle::kOneAnswer20>},
        {"password/map-screen", made<PasswordPuzzle, PasswordPuzzle::kOneAnswer20>},
        {"riddle", made<PasswordPuzzle, PasswordPuzzle::kRiddle>},
        {"typing-quiz", made<TypingPuzzle>},
    });
}

}  // namespace krol::game

#ifdef KROL_ENGINE_QUERY
#include "../../testaids/puzzles/word_puzzles.inc"
#endif
