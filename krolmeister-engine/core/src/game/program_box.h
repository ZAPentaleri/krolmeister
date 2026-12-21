// Part of the Krolmeister Project (2019-2026).

// The original's message box over the game while play goes on: the boxes the original games show with the makers'
// hidden DebugOutput setting on (games 14 to 17's warnings and fatal errors, games 26 to 32's error and warning lines).
// One interface for both engine families (Engine::setBoxShower, LuaGame::setBoxShower), given once by each client:
// the box carries the original's caption, its text and its mark, and returns to the game on OK, the game's frames
// paused while it is up. Every word in it is the original's, from the package.
#pragma once

#include <deque>
#include <mutex>
#include <string>

namespace krol::game {

class BoxShower {
public:
    // The box's mark: a warning's (an exclamation mark) or a fatal error's (a stop mark).
    enum class Mark { Warning, Stop };
    virtual ~BoxShower() = default;
    // Shows the box (the text, the caption and the mark, with an OK button). A client that can wait does so here
    // until OK is pressed (the frame waiting with it); one that cannot (see QueuedBoxes) returns at once and ticks no
    // frame of the game until the box is closed.
    virtual void show(const std::string& text, const std::string& caption, Mark mark) = 0;
};

// The boxes of a client that cannot wait inside a frame (the browser's worker, Android's frame thread): kept in the
// order shown, the client showing the first, ticking no frame while any is kept, and closing it on OK.
class QueuedBoxes : public BoxShower {
public:
    struct Box {
        std::string text, caption;
        Mark mark = Mark::Warning;
    };
    void show(const std::string& text, const std::string& caption, Mark mark) override {
        std::lock_guard<std::mutex> hold(lock_);
        boxes_.push_back(Box{text, caption, mark});
    }
    // Whether a box is up or waits to be shown: the game's frames are not ticked meanwhile.
    bool waiting() const {
        std::lock_guard<std::mutex> hold(lock_);
        return !boxes_.empty();
    }
    // The first box, for the client to show; false when there is none, or it has been handed out and is up now.
    bool takeToShow(Box& box) {
        std::lock_guard<std::mutex> hold(lock_);
        if (boxes_.empty() || up_) return false;
        box = boxes_.front();
        up_ = true;
        return true;
    }
    // The box up now closed with OK: the next is shown, or the game goes on.
    void closed() {
        std::lock_guard<std::mutex> hold(lock_);
        if (!boxes_.empty()) boxes_.pop_front();
        up_ = false;
    }

private:
    mutable std::mutex lock_;
    std::deque<Box> boxes_;
    bool up_ = false;
};

}  // namespace krol::game
