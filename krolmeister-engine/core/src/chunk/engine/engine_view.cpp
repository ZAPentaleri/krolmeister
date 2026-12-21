// Part of the Krolmeister Project (2019-2026).

#include "engine_internal.h"

#include <cctype>

#include <tuple>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "../records/records.h"

namespace krol::game {

// ── turning and scrolling the view ───────────────────────────────────────

void Engine::turnView(int direction) {
    const uint32_t frames = background_ ? background_->frameCount() : 0;
    Rect held;
    if (popupPointerHold(held)) return;  // (the scene's turning out of reach while the pointer is
                                         // held: see pressBarButton)
    if (screen_now_ != Screen::Game || frames <= 1 || moveCooldownMs_ != 0 || direction == 0) return;
    turnViewFrame(direction < 0);
    moveCooldownMs_ = boot_.slowMoveMs;
}

// One step of a turning view, as its edge or (games 1 and 2) an arrow key turns it: toward the left the next frame
// of the background, toward the right the one before, round from either end. (Games 1 and 2:
// by the scene summary's step word, and past an end to the other end when its wrap word is 1, else held at
// that end. Every scene of both games steps by 1; all go round but two of game 2's, which stop at their ends.
// Game V01: the same, by its summary's own two words.)
void Engine::turnViewFrame(bool left) {
    const uint32_t frames = background_ ? background_->frameCount() : 0;
    if (frames <= 1) return;
    if (!has(Feature::viewTurnsByWords)) {
        current_.frame = uint16_t(left ? (current_.frame + 1) % frames : (current_.frame + frames - 1) % frames);
        return;
    }
    const int32_t last = int32_t(frames) - 1;
    int32_t to = int32_t(current_.frame) + (left ? viewStep_ : -viewStep_);
    if (to > last) to = viewWrap_ == 1 ? 0 : last;
    else if (to < 0) to = viewWrap_ == 1 ? last : 0;
    current_.frame = uint16_t(to);
}

// (Games 1 and 2: an edge turns the view only when the scene's wrap word is 1, or it is 2
// and the view is not yet at that way's end; with 0 the edges turn nothing. Game V01 and games 3 to 5: the
// same.)
bool Engine::edgeTurns(bool left) const {
    if (!has(Feature::viewTurnsByWords)) return true;
    const uint32_t frames = background_ ? background_->frameCount() : 0;
    if (viewWrap_ == 1) return true;
    if (viewWrap_ != 2 || frames == 0) return false;
    return left ? current_.frame != frames - 1 : current_.frame != 0;
}

// (Game V01 and game 1 alike.) The way the pointer asks the view to turn. So in game 1
// the side edges turn nothing in the rows above the top line and below the bottom line of a scene of the view's size.
// Around the view lie lines at the
// summary's edges in from each side (the boot's view rectangle, its sides counted in); between the side lines, the
// strip from the top line up to the view's top less the summary's up-and-down width and 10 asks up (3) while the
// window is not at the film's top, and from the bottom line down to the view's bottom plus that width and 40 asks down
// (4) while it is not at the film's foot; between the top and bottom lines, the strip from the left line out to the
// view's left less the side width and 45 asks for the next frames (1), the right one for the frames before (2), each
// only as the edges' turn allows (edgeTurns); the four corners ask for both at once (5 up and next, 6 up and before, 7
// down and next, 8 down and before; the lower corners reach the view's foot plus the up-and-down width and its side
// plus the side width). A width of 0 turns nothing that way, and the corners need both. Game V01's strips are taken off
// the view too (handlePointer, choosePointerByViewRows), with the turning look of its pointer table; game 1's only over
// the view.
// (Games 3 to 5: the same strips, with no film window (no scene of theirs is taller than the view, so no up and down
// strips); their widths and the wrap word are the scene summary's (sceneTurnStripWords). They are asked only while the
// pointer's shape, placed at the pointer, has a pixel over the view, so they reach off the view as far as the shape's
// hot spot lies in from its side.)
int Engine::turnWay() const {
    if (!turnsByStrips() || screen_now_ != Screen::Game) return 0;
    // (The originals' rectangle has its right and bottom on the last column and row; boot_.viewport's are past them.)
    const Rect v{boot_.viewport.left, boot_.viewport.top, boot_.viewport.right - 1, boot_.viewport.bottom - 1};
    const int32_t x = pointerX_, y = pointerY_;
    if (!filmWindow()) {
        const Rect& s = pointerShapeAround_;
        if (x + s.right <= v.left || x + s.left > v.right || y + s.bottom <= v.top || y + s.top > v.bottom) return 0;
    }
    const int32_t leftLine = v.left + boot_.horizontalEdge - 1, rightLine = v.right - boot_.horizontalEdge + 1;
    const int32_t topLine = v.top + boot_.verticalEdge - 1, bottomLine = v.bottom - boot_.verticalEdge + 1;
    const FilmWindow& w = filmWindow_;
    const int32_t rows = boot_.viewport.height();
    const bool up = w.upDownStrip != 0 && w.top > 0, down = w.upDownStrip != 0 && w.top + rows < w.height;
    const bool side = w.sideStrip != 0;  // (cleared as a one-frame scene loads, see loadScene)
    const bool topBand = y >= v.top - w.upDownStrip - 10 && y <= topLine;
    const bool middleX = x >= leftLine && x <= rightLine, middleY = y >= topLine && y <= bottomLine;
    const bool leftBand = x >= v.left - w.sideStrip - 45 && x <= leftLine;
    const bool rightBand = x >= rightLine && x <= v.right + w.sideStrip + 45;
    if (up && topBand && middleX) return 3;
    if (down && y >= bottomLine && y <= v.bottom + w.upDownStrip + 40 && middleX) return 4;
    if (side && edgeTurns(true) && middleY && leftBand) return 1;
    if (side && edgeTurns(false) && middleY && rightBand) return 2;
    if (side && up && edgeTurns(true) && topBand && leftBand) return 5;
    if (side && up && edgeTurns(false) && topBand && rightBand) return 6;
    const bool lowBand = y >= bottomLine && y <= v.bottom + w.upDownStrip;
    if (side && down && edgeTurns(true) && lowBand && x >= v.left - w.sideStrip && x <= leftLine) return 7;
    if (side && down && edgeTurns(false) && lowBand && x >= rightLine && x <= v.right + w.sideStrip) return 8;
    return 0;
}

// (Game V01 and game 1.) One step of a way: up and down move the window by the summary's
// step, kept within the film (a step past either end goes only to it); the frames turn as the edges turn them.
void Engine::stepFilmWindow(int way) {
    const int32_t rows = boot_.viewport.height();
    FilmWindow& w = filmWindow_;
    if (way == 3 || way == 5 || way == 6) w.top = std::max(w.top - w.step, 0);
    if (way == 4 || way == 7 || way == 8) w.top = std::max(std::min(w.top + w.step, w.height - rows), 0);
    current_.verticalOffset = uint16_t(w.top);
    if (way == 1 || way == 5 || way == 7) turnViewFrame(true);
    if (way == 2 || way == 6 || way == 8) turnViewFrame(false);
}

// ---- The arrow keys in play (games 1 to 15 and 18, game V01) ----
// Games 1 and 2 and game V01: an arrow key going down while a scene is being played (no
// conversation running, the map not up, the movement setting on) asks for a way: left 1, right 2, up 3, down 4, the
// same word the turning edges set. It sets the key's word, which leaves the edges and (games 1 and 2) the pointer's
// step out until a key that set it is let go, and marks the key down plain, or fast when Ctrl is held as it goes down;
// the key then goes no further. Each repeat of a held key does all of this again. Letting go of an arrow key marked
// down clears its marks and the key's word, in any state.
// (Games 3 to 9: the same, game 2's form, the pointer held as game 2 holds it; the
// key handler then ends, and the raycast maze (games 3 and 6) reads the same marks, so here the key also goes on to
// the running records (see RaycastPuzzle::windowsKey).)
// (Games 10 to 15: the same way and marks, with no word of the keys' own: the way
// lasts to the pointer's next step, which clears it and asks the edges anew, so a held key turns the view as the
// system repeats it; nothing else is left out meanwhile. Letting go clears the key's marks.)
// (Games 16 and 17: no arrow key turns the view. Game 16's key handler compares none of the
// four, and only its snowmobile course reads them, as held (see DrivingPuzzle); game 17's offers them to the
// interface's key event, which its scene's background leaves untaken, and to its puzzles as they read them.
// Game 18: an arrow key going down, not a repeat, is offered to the interface's arrow event,
// which the scene's background takes while its picture has more than one frame: Left asks the way of the left edge,
// Right that of the right edge, both at once (the time of the last turn put back, as a click at an edge does); Up and
// Down it leaves. The key then goes no further. Any arrow key let go drops the way, and so does the pointer's next
// move (as the edges ask anew), so the edges turn nothing more until the pointer moves; the turn itself is the
// background's (see stepBackgroundTurn).)
bool Engine::takeArrowKey(int code, bool down, bool repeat) {
    if (code < 37 || code > 40) return false;
    ArrowKeyState& a = arrowKeys_;
    const size_t k = size_t(code - 37);  // left, up, right, down
    if (arrowKeysTurnBackground()) {
        if (!down) {
            backgroundWay_ = 0;
            return false;
        }
        const uint32_t frames = background_ ? background_->frameCount() : 0;
        if (repeat || screen_now_ != Screen::Game || loading_ || frames <= 1 || (code != 37 && code != 39)) return false;
        backgroundWay_ = code == 37 ? 1 : 2;
        moveCooldownMs_ = 0;
        return true;
    }
    if (!arrowKeysInPlay()) return false;
    if (!down) {
        if (a.plain[k] || a.fast[k]) {
            a.plain[k] = a.fast[k] = false;
            a.on = false;
        }
        return false;
    }
    if (screen_now_ != Screen::Game || loading_ || mapOpen_ || talking_ != nullptr || movementOff_) return false;
    static const int kWays[4] = {1, 3, 2, 4};
    a.plain[k] = a.fast[k] = false;
    a.way = kWays[k];
    if (arrowKeyWord()) {
        // (Games 2 to 9: where the pointer's step last left the pointer, which is where it is held meanwhile; see
        // takePointerMove.)
        if (!a.on) {
            a.holdX = pointerX_;
            a.holdY = pointerY_;
        }
        a.on = true;
    }
    (controlHeld_ ? a.fast : a.plain)[k] = true;
    return has(Feature::arrowKeysStopThere);
}

// Each frame of a scene being played, before the pointer's step: with an arrow key marked down and a way asked, once
// the turning time has run out, a step that way: left and right turn the view a frame (turnViewFrame); up and down move
// the film window of a scene taller than the view (game V01 and game 1, stepFilmWindow). The next step then waits
// the summary's slow time while a key is down plain, else its fast time. (A key marked fast steps only once all
// the scene's frames are loaded, which Krolmeister has at once.) A way no key's word holds is dropped at the pointer's
// step, as the edges then ask anew.
// (Games 3 to 15: the same step, which the edges share; up and down move the film window
// they keep for a scene taller than the view, and no scene of games 3 to 15 is taller, so they move nothing
// (see filmWindow). Games 3 to 11: no step while the raycast maze runs (Record::holdsView).)
// (Game 18: the keys' way is the background's, turned by its own step; see stepBackgroundTurn.)
void Engine::stepArrowKeys() {
    ArrowKeyState& a = arrowKeys_;
    if (!arrowKeysInPlay()) return;
    if (screen_now_ != Screen::Game || loading_ || mapOpen_) return;
    const bool plain = std::any_of(a.plain.begin(), a.plain.end(), [](bool b) { return b; });
    const bool fast = std::any_of(a.fast.begin(), a.fast.end(), [](bool b) { return b; });
    if ((plain || fast) && a.way != 0 && moveCooldownMs_ == 0 && !viewHeldByRecord()) {
        if (a.way == 1 || a.way == 2) turnViewFrame(a.way == 1);
        else if (filmWindow()) stepFilmWindow(a.way);  // (game V01 and game 1: up and down move the film window)
        moveCooldownMs_ = plain ? boot_.slowMoveMs : uint32_t(std::max<int16_t>(boot_.fastMoveWord, 1));
    }
    if (!a.on) a.way = 0;
}

// (Games 16, 17 and 18: the scene's background turns the view by its own step, each frame,
// which its edges (handlePointer) and game 18's Left and Right keys (takeArrowKey) share: with a way asked, a frame
// that way once 500 ms have gone since the last turn, or 200 ms while the right button is held. Both times are the
// games' own; no summary's time is read for them. A press or a key that asks the way puts the last turn's time
// back, so it turns at once. Only the pointer's next move, a press elsewhere, a key let go (game 18) or the scene's
// new background drops the way: a press at an edge let go with the pointer still turns on.)
void Engine::stepBackgroundTurn() {
    if (!backgroundTurns() || backgroundWay_ == 0) return;
    const uint32_t frames = background_ ? background_->frameCount() : 0;
    if (screen_now_ != Screen::Game || loading_ || frames <= 1 || viewHeldByRecord()) return;
    // (The 500 ms counted down from the last turn: 200 ms have gone once 300 are left.)
    if (moveCooldownMs_ == 0 || (rightDown_ && moveCooldownMs_ <= 300)) {
        turnViewFrame(backgroundWay_ == 1);
        moveCooldownMs_ = 500;
    }
}

void Engine::setViewFrame(uint16_t frame) {
    const uint32_t frames = background_ ? background_->frameCount() : 0;
    if (screen_now_ != Screen::Game || frames <= 1) return;
    current_.frame = uint16_t(frame % frames);
}

// ---- Scrolling for touch clients (DD-045) ----
// The original of an engine that moves the view by the arrow keys (games 1 and 2, game V01) is played on a touch
// screen without them: the client asks which ways the view can move now and offers its own controls for those (the
// classic view on-screen scroll arrows, the modern view a drag), each step one of the arrow keys' steps. A Krolmeister
// aid, not a part of the originals: the ways are those an arrow key would move the view now (the keys' gate: a scene
// played, no conversation, the map not up, the movement setting on): left and right where the scene turns and its wrap
// word lets it go on that way, up and down while the film window is short of the film's top or foot.
int Engine::scrollWays() const {
    // (Games 3 to 5 turn by the same words but offer no such aid.)
    if (!has(Feature::viewTurnsByWords) || has(Feature::sceneTurnStripWords)) return 0;
    if (screen_now_ != Screen::Game || loading_ || mapOpen_ || talking_ != nullptr || movementOff_) return 0;
    const uint32_t frames = background_ ? background_->frameCount() : 0;
    int ways = 0;
    if (frames > 1 && edgeTurns(true)) ways |= 1;
    if (frames > 1 && edgeTurns(false)) ways |= 2;
    if (filmWindow()) {
        if (filmWindow_.top > 0) ways |= 4;
        if (filmWindow_.top + boot_.viewport.height() < filmWindow_.height) ways |= 8;
    }
    return ways;
}

void Engine::scrollView(int way) {
    if (way < 1 || way > 4 || !(scrollWays() & (1 << (way - 1)))) return;
    if (way <= 2) turnViewFrame(way == 1);
    else stepFilmWindow(way);
}

}  // namespace krol::game
