// Part of the Krolmeister Project (2019-2026).

// The stand-in for a puzzle record whose mechanic the engine does not have: the puzzles it has are in the file of
// their kind (locks.cpp, board_games.cpp and the others in this folder).

#include "../records/records_internal.h"
#include "puzzle.h"

#include <algorithm>

namespace krol::game {

using namespace detail;

namespace {

// A puzzle whose mechanic this engine does not have yet. It asks the player
// whether to skip it, and applies the outcome the record stores for solving
// it or for leaving it. Where the outcomes sit comes from the package.
//
// The record's layout is otherwise unknown here, so its dependencies are
// found from the end: they are 16-byte entries of a recognizable shape.
class UnbuiltPuzzle : public Puzzle {
public:
    UnbuiltPuzzle(std::string mechanic, Engine::PuzzleInfo info) : mechanic_(std::move(mechanic)), info_(info) {}

    void read(In& in) override {
        const size_t start = in.pos();
        body_.clear();
        while (in.remaining() > 0) body_.push_back(in.u8());
        // (Games 1 and 2: their units, 12-byte conditions of a byte kind, label, value and "or" mark, and outcomes
        // of an 8-byte scene change, a word and the flag (see the package's `record_units`).)
        units_ = in.units;
        const size_t outcomeSize = size_t(units_.sceneChange) + 5;
        if (units_.condition == 12) {
            size_t end = body_.size();
            while (end >= 12) {
                const uint8_t* d = &body_[end - 12];
                if (d[0] == 0 || d[0] > 26 || d[3] > 1) break;
                end -= 12;
            }
            const size_t minimum = size_t(std::max({info_.solvedAt, info_.exitAt, 0})) + outcomeSize;
            end = std::max(end, std::min(minimum, body_.size()));
            while ((body_.size() - end) % 12 != 0 && end < body_.size()) ++end;
            in.seek(start + end);
            return;
        }
        // Walk back over trailing dependencies.
        size_t end = body_.size();
        while (end >= 16) {
            const uint8_t* d = &body_[end - 16];
            const uint16_t type = le16(d), orNext = le16(d + 6);
            const bool blank = std::all_of(d, d + 16, [](uint8_t b) { return b == 0; });
            if (blank || type == 0 || type > 26 || orNext > 1) break;
            // A condition's test value is small, and only the kinds that are about
            // time or counts use the four time fields.
            const bool usesTime = type >= 4 && type <= 10 && type != 7 && type != 8;
            const bool timerKind = type == 13 || type == 14 || (type >= 22 && type <= 25);
            bool plain = le16(d + 4) <= 100;
            if (!usesTime && !timerKind) {
                for (int i = 8; i < 16; i += 2) {
                    const int16_t v = int16_t(le16(d + i));
                    if (v != 0 && v != -1) plain = false;
                }
            }
            if (!plain) break;
            end -= 16;
        }
        const size_t minimum = size_t(std::max({info_.solvedAt, info_.exitAt, 0})) + 25;
        end = std::max(end, std::min(minimum, body_.size()));
        while ((body_.size() - end) % 16 != 0 && end < body_.size()) ++end;
        in.seek(start + end);  // the caller reads what follows as dependencies
    }

    void execute(Engine& e) override {
        if (state == State::Begin) {
            const bool canSkip = outcome(info_.solvedAt) != nullptr;
            e.showCaption(canSkip ? "This puzzle is not supported yet. You can skip it and carry on as if you had solved it."
                                  : "This puzzle is not supported yet, and it cannot be skipped yet either.",
                          true);
            std::vector<std::string> choices;
            if (canSkip) choices.push_back("Skip the puzzle");
            choices.push_back("Leave it for now");
            leaveChoice_ = int(choices.size()) - 1;
            e.setChoices(std::move(choices));
            e.log("unsupported puzzle: " + mechanic_ + " (" + description + ")");
            state = State::Run;
            return;
        }
        const int pick = e.pickedChoice();
        if (pick < 0) return;
        e.setChoices({});
        e.showCaption("");
        const uint8_t* chosen = outcome(pick == leaveChoice_ ? info_.exitAt : info_.solvedAt);
        if (chosen) {
            SceneChange to;
            to.scene = le16(chosen);
            to.frame = le16(chosen + 2);
            to.continueSound = le16(chosen + 6) != 0;
            const size_t flagAt = size_t(units_.sceneChange) + 2;
            e.setFlag(int16_t(le16(chosen + flagAt)), chosen[flagAt + 2]);
            e.changeScene(to);
            e.log(std::string(pick == leaveChoice_ ? "left" : "skipped") + " unsupported puzzle, to scene " + std::to_string(to.scene));
        } else {
            // The record does not say where leaving goes: return to where the player came from.
            SceneChange back = e.previousScene();
            back.continueSound = true;
            e.changeScene(back);
            e.log("left unsupported puzzle, back to scene " + std::to_string(back.scene));
        }
        done = true;
    }

private:
    const uint8_t* outcome(int32_t at) const {
        if (at < 0 || size_t(at) + size_t(units_.sceneChange) + 5 > body_.size()) return nullptr;
        return &body_[size_t(at)];
    }

    RecordUnits units_;
    std::string mechanic_;
    Engine::PuzzleInfo info_;
    Bytes body_;
    int leaveChoice_ = 0;
};

}  // namespace

std::unique_ptr<Record> detail::makeUnbuiltPuzzle(const std::string& mechanic, const Engine::PuzzleInfo& info) {
    return std::make_unique<UnbuiltPuzzle>(mechanic, info);
}

}  // namespace krol::game
