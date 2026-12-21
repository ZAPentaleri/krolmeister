// Part of the Krolmeister Project (2019-2026).

// The test aids of chunk/puzzles/word_puzzles.cpp's records, for the test tools only (see KROL_ENGINE_QUERY in
// chunk/engine.h): included at that file's end, in a build with the aids.

namespace krol::game {
namespace {

void QuizPuzzle::facts(std::vector<Fact>& out) const {
    exitFacts(out, exit_);
    outcomeFacts(out, solved_);
    // (Each box's own flag, set as the quiz is solved.)
    for (const Box& b : boxes_) {
        if (b.flag != kNoFlag) out.push_back({'f', b.flag, 1, ""});
    }
}

bool QuizPuzzle::testSolve(Engine& e) {
    if (state != State::Run) return false;
    for (const Box& b : boxes_) {
        if (b.flag != kNoFlag) e.setFlag(b.flag, 1);
    }
    solved_.apply(e);
    finish();
    return true;
}

// For tests: an answer the box being typed in takes.
// (Game 17, as game 15's quiz tells them: "typed", what the box being typed in holds; "right", a 1 for each box
// that is right and a 0 for the others. The self-play aid gives an answer in with Enter only when it knows what
// is typed, and game 17's book pages ask for it.)
std::string QuizPuzzle::testText(const std::string& name) const {
    if (tellsTyped_ && name == "typed") return current_ < boxes_.size() ? boxes_[current_].text : "";
    if (tellsTyped_ && name == "right") {
        std::string out;
        for (const Box& box : boxes_) out += box.right ? '1' : '0';
        return out;
    }
    return name == "answer" && current_ < boxes_.size() ? boxes_[current_].answers[0] : "";
}

bool QuizPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    // ("exit": the middle of the way out.)
    if (name == "exit") {
        middlePoint(exitSpot_, x, y);
        return !exitSpot_.empty();
    }
    return false;
}

void WordFindPuzzle::facts(std::vector<Fact>& out) const {
    exits_.facts(out);
    sceneFact(out, solvedScene_);
    for (const Word& w : words_) {
        if (w.flag != kNoFlag) out.push_back({'f', w.flag, 1, ""});
    }
}

bool WordFindPuzzle::testSolve(Engine& e) {
    if (state != State::Run) return false;
    for (const Word& w : words_) e.setFlag(w.flag, 1);
    e.changeScene(solvedScene_);
    finish();
    return true;
}

// For tests: "next" is the next letter of the current word's cells, in the order the record lists them.
bool WordFindPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    Rect r;
    if (name == "exit") {
        if (exits_.empty()) return false;
        r = exits_[0].area;
    } else if (name == "next" && state == State::Run && !allFound_ && !filmPlaying_ && current_ < words_.size()) {
        const Word& w = words_[current_];
        for (const auto& cell : w.answer) {
            const int i = letterAtCell(w, cell);
            if (i >= 0 && !chosen_[size_t(i)]) {
                r = w.letters[size_t(i)];
                break;
            }
        }
        if (r.empty()) return false;
    } else {
        return false;
    }
    middlePoint(r, x, y);
    return true;
}

int WordFindPuzzle::letterAtCell(const Word& w, const Cell& cell) const {
    for (size_t i = 0; i < w.letters.size(); ++i) {
        if (cellOf(w.letters[i]) == cell) return int(i);
    }
    return -1;
}

void DecoderPuzzle::facts(std::vector<Fact>& out) const {
    outcomeFacts(out, solved_);
    exitFacts(out, way_);
}

bool DecoderPuzzle::testSolve(Engine& e) { return solveFlagThenScene(e, solved_); }

// For tests: "answer", keys that type the first of the words the table can type (empty if none can be).
std::string DecoderPuzzle::testText(const std::string& name) const {
    if (name == "line") return line_;
    if (name != "answer") return "";
    for (const std::string& w : words_) {
        std::string keys;
        if (typeOut(w, 0, keys)) return keys;
    }
    return "";
}

// Keys that type `word` from position `at`, by the table; false if it cannot be typed.
bool DecoderPuzzle::typeOut(const std::string& word, size_t at, std::string& keys) const {
    if (at == word.size()) return true;
    for (const Sub& s : subs_) {
        if (s.output.empty() || word.compare(at, s.output.size(), s.output) != 0) continue;
        const size_t before = keys.size();
        keys += s.keys;
        if (typeOut(word, at + s.output.size(), keys)) return true;
        keys.resize(before);
    }
    return false;
}

void HangmanPuzzle::facts(std::vector<Fact>& out) const {
    const char* const kWhy[] = {"sequence", "", "lost"};
    int k = 0;
    for (const SoundedEnding* o : {&bySequence_, &won_, &lost_}) {
        const std::string why = kWhy[k++];
        if (o == &bySequence_ && sequence_.empty()) continue;  // (no sequence: that ending cannot come about)
        if (o->change.scene != kNoScene) out.push_back({'s', o->change.scene, 1, why});
        if (o->flag.label != kNoFlag) out.push_back({'f', o->flag.label, o->flag.value, why});
    }
    exitFacts(out, way_);
}

bool HangmanPuzzle::testSolve(Engine& e) {
    if (state != State::Run) return false;
    e.changeScene(won_.change);
    e.setFlag(won_.flag);
    finish();
    return true;
}

// For tests: "letter:C" is the middle of letter C on the alphabet; "next", the first letter of the word not yet
// played; "word" the word being played.
bool HangmanPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    char wanted = 0;
    // ("for:SCENE" or "forflag:FLAG": toward the ending that leads there or sets it. The sequence's ending is
    // played by its letters in order; the word's, as "next".)
    const bool forSequence = state == State::Run &&
                             namesOutcome(name, bySequence_);
    const bool forWord = state == State::Run &&
                         namesOutcome(name, won_);
    if (forSequence) {
        if (played_.size() >= sequence_.size() || sequence_.compare(0, played_.size(), played_) != 0) return false;
        wanted = sequence_[played_.size()];
    } else if ((name == "next" || forWord) && state == State::Run) {
        for (char c : word_) {
            if (played_.find(c) == std::string::npos) {
                wanted = c;
                break;
            }
        }
    } else if (name.rfind("letter:", 0) == 0 && name.size() >= 8) {
        wanted = name[7];
    }
    if (wanted == 0) return false;
    for (const Letter& l : letters_) {
        if (l.letter != wanted) continue;
        middlePoint(l.place, x, y);
        return true;
    }
    return false;
}

std::string HangmanPuzzle::testText(const std::string& name) const { return name == "word" ? word_ : ""; }

void LetterGridPuzzle::facts(std::vector<Fact>& out) const {
    outcomeFacts(out, solved_);
    exitFacts(out, way_);
}

bool LetterGridPuzzle::testSolve(Engine& e) { return solveFlagThenScene(e, solved_); }

// For tests: "next", a cell to click toward the answer (a wrong mark first taken away).
bool LetterGridPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (name != "next" || !engine_) return false;
    for (size_t r = 0; r < targets_.size(); ++r) {
        const int16_t want = targets_[r];
        if (want == kAnyColumn) continue;
        const int32_t marked = engine_->remembered(markKey(r)) - 1;
        size_t column = 0;
        if (marked >= 0 && marked != want) column = size_t(marked);  // take the wrong one away
        else if (marked < 0 && want >= 0) column = size_t(want);
        else continue;
        const Rect cell = cellRect(column, r);
        middlePoint(cell, x, y);
        return true;
    }
    return false;
}

void FlaggedQuizPuzzle::facts(std::vector<Fact>& out) const {
    if (showOnly_) return;
    if (solved_.change.scene != kNoScene && solved_.change.scene != fromScene) out.push_back({'s', solved_.change.scene, 1, ""});
    flagFact(out, solved_.flag);
    for (const Box& box : boxes_) {
        if (box.rightFlag != kNoFlag) out.push_back({'f', box.rightFlag, 1, ""});
        if (box.rightFlag != kNoFlag) out.push_back({'f', box.rightFlag, 0, ""});  // wrong answer clears it
        if (box.filledFlag != kNoFlag) out.push_back({'f', box.filledFlag, 1, ""});
    }
    // (The places that only set a flag, or lead to a scene.)
    for (const WayOut& w : spots_) {
        flagFact(out, w.flag);
        sceneFact(out, w.change);
    }
    sceneFact(out, exit_.change, "exit");
    if (exit_.flag.label != kNoFlag) out.push_back({'f', exit_.flag.label, 1, "exit"});
}

bool FlaggedQuizPuzzle::testSolve(Engine& e) {
    if (state != State::Run || showOnly_) return false;
    for (const Box& box : boxes_) {
        if (box.rightFlag != kNoFlag) e.setFlag(box.rightFlag, 1);
        if (box.filledFlag != kNoFlag) e.setFlag(box.filledFlag, 1);  // (each box filled in, as answered)
    }
    e.setFlag(solved_.flag);
    if (solved_.change.scene != kNoScene && solved_.change.scene != e.currentScene().scene) e.changeScene(solved_.change);
    finish();
    return true;
}

// For tests: "answer", an answer the box being typed in takes; "typed", what the box holds.
std::string FlaggedQuizPuzzle::testText(const std::string& name) const {
    if (current_ >= boxes_.size()) return "";
    if (name == "answer") return boxes_[current_].answers.empty() ? "" : boxes_[current_].answers[0];
    if (name == "typed") return withoutCursor(boxes_[current_].text);
    if (name == "right") {  // (a 1 for each box that is right, a 0 for the others)
        std::string out;
        for (const Box& box : boxes_) out += box.right ? '1' : '0';
        return out;
    }
    if (name == "answers") {  // (every answer the box being typed in takes)
        std::string out;
        for (const std::string& answer : boxes_[current_].answers) out += "[" + answer + "]";
        return out;
    }
    return "";
}

bool FlaggedQuizPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    if (name == "exit" && !exit_.area.empty()) {
        middlePoint(exit_.area, x, y);
        return true;
    }
    // ("forflag:N" and "for:SCENE": a place that sets that flag, or leads to that scene.)
    int want = 0;
    const bool byFlag = numberAfter(name, "forflag:", want), byScene = !byFlag && numberAfter(name, "for:", want);
    if ((byFlag || byScene) && state == State::Run && stage_ == Stage::Typing) {
        for (const WayOut& w : spots_) {
            if (w.area.empty() || (byFlag ? (w.flag.label != want || (engine_ && engine_->flag(w.flag.label, w.flag.value))) : int(w.change.scene) != want)) continue;
            middlePoint(w.area, x, y);
            return true;
        }
        return false;
    }
    // ("box": the middle of the first box not yet right.)
    if (name == "box") {
        for (const Box& box : boxes_) {
            if (box.right) continue;
            middlePoint(box.area, x, y);
            return true;
        }
    }
    return false;
}

void ChatPuzzle::facts(std::vector<Fact>& out) const {
    // (Which scripted word is spelled is the player's choice: each flag but the end flag apart, labeled.)
    for (const Scripted& s : scripted_) {
        if (s.flag != 0xFFFF) out.push_back({'f', int16_t(s.flag), 1, s.flag == endFlag_ ? "" : "word" + std::to_string(s.flag)});
    }
    if (endFlag_ != 0xFFFF) out.push_back({'f', int16_t(endFlag_), 1, ""});
}

// For tests: the chat ended as a word grown too long ends it, its parting reply due at once.
bool ChatPuzzle::testSolve(Engine& e) {
    if (state != State::Run || endFlag_ == 0xFFFF) return false;
    reply_ = parting_.empty() ? "" : e.text(parting_[0]);
    pendingFlag_ = endFlag_;
    waiting_ = true;
    sentAtMs_ = replyAtMs_ = e.totalTimeMs();
    return true;
}

// For tests and the self-play aid: the text "word" is the word so far; "moves:WORD" the moves that spell WORD on.
std::string ChatPuzzle::testText(const std::string& name) const {
    if (name == "word") return word_;
    if (name.rfind("moves:", 0) == 0 && engine_) return movesFor(*engine_, name.substr(6));
    return "";
}

// The moves that spell a word on from the word so far (the first piece, each letter's file and rank in the grid).
std::string ChatPuzzle::movesFor(const Engine& e, const std::string& wanted) const {
    const std::string want = upper(e.text(wanted).empty() ? wanted : e.text(wanted));
    if (want.compare(0, word_.size(), upper(word_)) != 0) return "";
    const std::string pieces = alphabet(e, 0), files = alphabet(e, 1), ranks = alphabet(e, 2);
    std::string out;
    for (size_t i = word_.size(); i < want.size(); ++i) {
        bool found = false;
        for (size_t r = 0; r < grid_.size() && !found; ++r) {
            const std::string row = upper(e.text(grid_[r]));
            const size_t f = row.find(want[i]);
            if (f == std::string::npos || f >= files.size() || r >= ranks.size() || pieces.empty()) continue;
            out += (out.empty() ? "" : " ") + std::string(1, pieces[0]) + files[f] + ranks[r];
            found = true;
        }
        if (!found) return "";
    }
    return out;
}

void PasswordPuzzle::facts(std::vector<Fact>& out) const {
    exitFacts(out, exit_);
    outcomeFacts(out, solved_);
}

bool PasswordPuzzle::testSolve(Engine& e) { return solveWith(e, solved_); }

bool PasswordPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    // ("exit": the middle of the way out.)
    if (name == "exit") {
        middlePoint(exitSpot_, x, y);
        return !exitSpot_.empty();
    }
    return false;
}

// For tests: the text "answer" is what is to be typed now, each field ended by the Enter key: the first of
// the names (if the name is still to be given) and the first of the passwords. It is read from the game.
std::string PasswordPuzzle::testText(const std::string& name) const {
    if (name != "answer" || state != State::Run) return {};
    std::string out;
    if (form_ == kRiddle) {
        if (stage_ != Stage::Name || asked_ < 0) return {};
        for (const std::string& a : riddles_[size_t(asked_)].answers) {
            if (!a.empty()) return a + char(kEnter);
        }
        return {};
    }
    if (stage_ == Stage::Name && !names_.empty()) out += names_.front() + char(kEnter);
    if ((stage_ == Stage::Name || stage_ == Stage::Password) && !passwords_.empty()) out += passwords_.front() + char(kEnter);
    return out;
}

void TypingPuzzle::facts(std::vector<Fact>& out) const {
    sceneFact(out, passed_);
    if (passedFlag_ != kNoFlag) out.push_back({'f', passedFlag_, 1, ""});
}

bool TypingPuzzle::testSolve(Engine& e) {
    if (state != State::Run) return false;
    e.changeScene(passed_);
    e.setFlag(passedFlag_, 1);
    finish();
    return true;
}

// "balloon": the character of a balloon that can be popped now.
std::string TypingPuzzle::testText(const std::string& name) const {
    if (name != "balloon") return "";
    for (const Balloon& b : balloons_) {
        if (b.state == Balloon::kFloating) return std::string(1, char(b.character));
    }
    return "";
}

bool TypingPuzzle::testPoint(const std::string& name, int32_t& x, int32_t& y) const {
    // ("exit": the middle of the way out.)
    if (name == "exit") {
        middlePoint(exitSpot_, x, y);
        return !exitSpot_.empty();
    }
    return false;
}

}  // namespace
}  // namespace krol::game
