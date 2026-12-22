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
#include "engine_panelhost.h"

namespace krol::game {

// ── the pointer ──────────────────────────────────────────────────────────

// The inventory pop-up when open, and the held item shown over the inventory button.
// Pointer shapes: three tables of the same length (pictures, pictures again, hot spots),
// then 20 bytes about the conversation video that are read elsewhere.
void Engine::loadPointers(const Bytes& table) {
    // (Game V01: 26 kinds of four looks each, every look's place in its picture (kind by kind,
    // look by look), then every look's hot spot in the same order; then the rectangle of the view's rows (edges in) and
    // the place a conversation's start moves the pointer to, two 16-bit words. Kind 0 is the pointer over the view's
    // rows, kind 1 off them (both in the OB0 picture), kinds 2 to 25 the items' (the inventory's pointer picture);
    // the looks are plain, lit, over a turning strip, and over a place that moves on (see choosePointerByViewRows).)
    // (Games 1 and 2: the same form, as many shapes as the table's size gives, in sets of four
    // looks in game 1 and five in game 2 (the same four first): set 0 over the view, set 1 off it, set 2 a third of the
    // game's own, then one set for each item, its number + 3, in the items' pointer picture; see choosePointerSet.)
    // (Games 3 to 9 (game 3's load copies the chunk whole and makes its sizes table set by set,
    // 21 sets of 8; the others index it by set x 12, 16 or 20 types): the same form, one set per type count, the count
    // being the table's shapes over its sets (3 and one per item); see pointerTypeTable.)
    const size_t setCount = boot_.items.size() + 3;
    const bool rowsOf24 = table.size() >= 20 + 24 && (table.size() - 20) % 24 == 0;
    const size_t typeCount = rowsOf24 ? (table.size() - 20) / 24 / setCount : 0;
    pointerTypeTable_ = has(Feature::pointerTypeSets) && rowsOf24 && (table.size() - 20) / 24 == typeCount * setCount &&
                      typeCount >= 8 && typeCount <= 20 && typeCount % 4 == 0;
    const bool inSets = (pointerTableInSets() || pointerTypeTable_) && rowsOf24;
    if (has(Feature::bootSummaryWithPalette) || inSets) {
        const size_t looks = pointerTypeTable_ ? typeCount : has(Feature::fivePointerLooks) ? 5 : 4, count = has(Feature::bootSummaryWithPalette) ? 26 * looks : (table.size() - 20) / 24;
        if (table.size() < count * 24 + 20) return;
        In rects(table), spots(table), tail(table);
        spots.seek(count * 16);
        for (size_t n = 0; n < count; ++n) {
            BootData::PointerShape shape;
            shape.source = rects.rect();
            shape.hotX = spots.s32();
            shape.hotY = spots.s32();
            boot_.pointerShapes.push_back(shape);
        }
        tail.seek(count * 24);
        Rect rows;
        rows.left = tail.s32();
        rows.top = tail.s32();
        rows.right = tail.s32();
        rows.bottom = tail.s32();
        boot_.pointerViewRows = rows;
        boot_.talkPointerBottom = rows.bottom;
        boot_.talkPointerX = tail.s16();
        boot_.talkPointerY = tail.s16();
        boot_.talkPointerRead = true;
        boot_.pointerKinds = has(Feature::bootSummaryWithPalette) ? 2 : 3;
        boot_.pointerLooks = looks;
        return;
    }
    // The later form: the two pictures' names, then every shape's place in its picture, then every shape's
    // hot spot, then 20 bytes about the pointer in a conversation.
    if ((table.size() - 20) % 40 != 0 && table.size() >= 86 + 24 && (table.size() - 86) % 24 == 0) {
        const size_t count = (table.size() - 86) / 24;
        In names(table), rects(table), spots(table);
        boot_.pointerImage = names.name();
        boot_.itemPointerImage = names.name();
        rects.seek(66);
        spots.seek(66 + count * 16);
        for (size_t n = 0; n < count; ++n) {
            BootData::PointerShape shape;
            shape.source = rects.rect();
            shape.hotX = spots.s32();
            shape.hotY = spots.s32();
            boot_.pointerShapes.push_back(shape);
        }
        const size_t items = boot_.items.size() * 2;
        boot_.pointerKinds = count > items ? (count - items) / 2 : count / 2;
        return;
    }
    if (table.size() < 20 + 40) return;
    const size_t count = (table.size() - 20) / 40;
    In rects(table), spots(table);
    spots.seek(count * 32);
    for (size_t n = 0; n < count; ++n) {
        BootData::PointerShape shape;
        shape.source = rects.rect();
        shape.hotX = spots.s32();
        shape.hotY = spots.s32();
        boot_.pointerShapes.push_back(shape);
    }
    // (The last 20 bytes, game 12: the viewport's left, top, right and bottom (edges in), then the
    // place a conversation's start moves the pointer to, two 16-bit words; see Engine::pointerHold.)
    In tail(table);
    tail.seek(count * 40 + 12);
    boot_.talkPointerBottom = tail.s32();
    boot_.talkPointerX = tail.s16();
    boot_.talkPointerY = tail.s16();
    boot_.talkPointerRead = true;
    // Every inventory item has a pair at the end; what comes before is the game's own.
    const size_t items = boot_.items.size() * 2;
    boot_.pointerKinds = count > items ? (count - items) / 2 : count / 2;
}

// Which pointer the original would show for what is under it now.
// The pointer shape the original shows over a record's place, emulated: by the kind of
// record, and by whether an item is in hand. overItem is set where the shape shows even with an item in hand
// (otherwise the item itself is the pointer). -1: no shape of the record's own.
int32_t Engine::placeShape(const Record& r, bool held, bool& overItem) const {
    overItem = false;
    const int32_t named = r.cursor;
    // Someone who can be spoken to: the speech mark, whatever is in hand.
    // (Games 3 to 9: the hover's pointer for a record is by its type, every type but the scene
    // changes' the lit glass (type 1), a clip of someone's too; the item in hand stays the pointer there.)
    if (!r.character().empty()) {
        if (pointerTypeTable()) return held ? -1 : 1;
        overItem = true;
        return 3;
    }
    // (Games 3 to 9: every other place's look is its type's, as the package's `record_pointers` names it (see
    // recordPointer). The types that move on show it item in hand or not, the item first
    // marked: games 4 to 9 the moves 14 to 23, game 3 its ways out 14, 61 and 62; over any other the item stays.)
    if (pointerTypeTable()) {
        overItem = exitsShowKind3_ ? r.type == 14 || r.type == 61 || r.type == 62 : r.type >= 14 && r.type <= 23;
        return held && !overItem ? -1 : named;
    }
    switch (r.type) {
        case 11: case 12: case 98: case 99:
            // The shape the place names. One of the arrows (4 to 26) shows even with an item in hand.
            if (held && named > 3 && named < 27) overItem = true;
            return held && !overItem ? -1 : named;
        case 14: case 15: case 16: case 17: case 18: case 19: case 20: case 23: case 24: case 25: {
            // Each of these kinds of move has its own arrow, item in hand or not.
            static const int32_t shape[12] = {5, 8, 9, 10, 11, 6, 7, 0, 0, 8, 10, 11};
            overItem = true;
            return shape[r.type - 14];
        }
        case 27: case 66:
            return held ? -1 : named;
        case 122:
            return held ? -1 : 2;
        default:
            // (For other records the original shows the glass. The engine's puzzles name the shapes the
            // original sets for them through the same field, so it is honored here.)
            return held ? -1 : named;
    }
}

// (Game V01.) Each frame in play: with the shape's corner (the pointer less the hot spot of the
// shape shown) within the pointer table's rows of the view, kind 0, or the item in hand's own kind; otherwise kind 1,
// whatever is in hand. Then the look: over a turning strip (any way it asks) the turning look; otherwise over a place
// in the view, the moving-on look for a scene change (14) and the map's two calls (61, 62), the lit one for any other;
// otherwise plain. Off the view the lit look over the frame's buttons and the inventory box, but while a conversation
// runs only over its replies.
void Engine::choosePointerByViewRows() {
    pointerItem_ = -1;
    pointerOver_ = false;
    pointerPlayLook_ = -1;
    bool overBox = false;
    hoverFrameInventory(overBox);
    // (Game V01: the text box's thumb lit and dragged, a conversation running or not; its replies lit while
    // its words are up, see hoverFrameText.)
    bool overText = false;
    hoverFrameText(overText);
    int32_t w = 0, h = 0, hotX = 0, hotY = 0;
    shownPointerShape(w, h, hotX, hotY);
    const int32_t cornerY = pointerY_ - hotY;
    const bool rows = cornerY >= boot_.pointerViewRows.top && cornerY <= boot_.pointerViewRows.bottom;
    if (!rows) {
        pointerKind_ = 1;
        if (!choices_.empty() && !inventoryOpen_) {
            for (const Rect& area : choiceAreas_) pointerOver_ = pointerOver_ || area.contains(pointerX_, pointerY_);
        }
        pointerOver_ = pointerOver_ || overText;
        if (talking_ != nullptr) return;
        for (const BarButton& b : boot_.buttons) pointerOver_ = pointerOver_ || b.area.contains(pointerX_, pointerY_);
        pointerOver_ = pointerOver_ || overBox || (mapButtonLive() && pointerPictureWithin(mapButtonRect())) ||
                       overClockButton() || boot_.frameMenu.contains(pointerX_, pointerY_) ||
                       boot_.frameHelp.contains(pointerX_, pointerY_);
        return;
    }
    pointerKind_ = 0;
    pointerItem_ = heldItem_;
    if (!movementOff_ && !arrowKeys_.on && turnWay() != 0) {
        pointerPlayLook_ = 2;
        return;
    }
    int32_t vx = 0, vy = 0;
    if (!pointerInViewport(vx, vy) || talking_ != nullptr) return;
    for (const auto& r : records_) {
        if (!r->active || r->done || !touches(*r, vx, vy)) continue;
        if (r->type == 14 || r->type == 61 || r->type == 62) pointerPlayLook_ = 3;
        else pointerOver_ = true;
        return;
    }
}

void Engine::choosePointer() {
    if (has(Feature::pointerKindByViewRows)) {
        choosePointerByViewRows();
        return;
    }
    pointerPlayLook_ = -1;
    // (Games 1 and 2: the text box's thumb taken and dragged, and the pointer lit over a reply, as game V01's; see
    // hoverFrameText.)
    bool overText = false;
    const bool inText = boot_.frameTextBox.read && hoverFrameText(overText);
    choosePointerKind();
    lightInventorySlots();
    if (inText && overText) {
        pointerKind_ = pointerArrow();
        pointerOver_ = true;
    }
    if (pointerTableInSets()) choosePointerSet();
    if (has(Feature::turningStripsByShape)) {
        int32_t w = 0, h = 0, hotX = 0, hotY = 0;
        shownPointerShape(w, h, hotX, hotY);
        pointerShapeAround_ = w > 0 && h > 0 ? Rect{-hotX, -hotY, w - hotX, h - hotY} : Rect{0, 0, 1, 1};
    }
}

// (Games 1 and 2: the shape drawn is the set's entry plus the look. The kinds chosen above,
// in the later games' numbers, become the set and look: over the view set 0, or the item's set while one is in hand;
// lit (1) over a place; the turning look (2) is set by the edges themselves; the arrow (off the view, over the frame
// and its buttons) is set 1, lit over a button, and never the item; a place that moves on (kind 3) and a puzzle's way
// out show look 3 of set 0, item in hand or not. Over the view while a conversation has the floor (where Krolmeister
// shows the arrow) the set is the view's, set 0, plain: the conversation sent the item back as it began.)
void Engine::choosePointerSet() {
    if (pointerKind_ == pointerArrow()) {
        int32_t vx = 0, vy = 0;
        pointerKind_ = pointerInViewport(vx, vy) ? kPointerPlain : 1;
        pointerItem_ = -1;
        return;
    }
    if (pointerItem_ != -1) return;
    if (pointerKind_ == 1) {
        pointerKind_ = kPointerPlain;
        pointerOver_ = true;
    } else if (pointerKind_ == 3) {
        pointerKind_ = kPointerPlain;
        pointerPlayLook_ = 3;
    }
}

void Engine::choosePointerKind() {
    const int32_t lastKind = pointerKind_;
    const int16_t lastItem = pointerItem_;
    const bool lastOver = pointerOver_;
    const int8_t lastEdge = pointerEdgeWay_;
    // (Games 3 to 12: the pointer takes the view's shapes while the shape drawn last, every pixel of it, overlaps the
    // view by a pixel or more, though its hot spot may lie off the view; only then is it off the view.)
    bool shapeOverView = false;
    if (pointerAtShapeCorner() && !pointerTableInSets()) {
        int32_t w = 0, h = 0, hotX = 0, hotY = 0;
        shownPointerShape(w, h, hotX, hotY);
        const Rect drawn{pointerX_ - hotX, pointerY_ - hotY, pointerX_ - hotX + std::max(w, 1), pointerY_ - hotY + std::max(h, 1)};
        const Rect& v = boot_.viewport;
        shapeOverView = drawn.left < v.right && drawn.right > v.left && drawn.top < v.bottom && drawn.bottom > v.top;
    }
    pointerItem_ = -1;
    pointerOver_ = false;
    pointerEdgeWay_ = 0;
    // (Games 1 to 9: the inventory box on the frame, each frame; see hoverFrameInventory.)
    bool overFrameInventory = false;
    hoverFrameInventory(overFrameInventory);
    // (Game 17: the interface's pointer, once its panels set one through Engine_Cursor, is
    // shown in place of the scene's until they give it back with -1. Games 16 and 18: the same, and
    // what follows for 17 holds for them too.)
    const bool setByRecords = has(Feature::pointerSetByRecords);
    if (setByRecords && interfacePointer_ >= 0) {
        pointerKind_ = interfacePointer_;
        return;
    }
    int32_t vx = 0, vy = 0;
    // Over a reply of a conversation: the arrow, lit, whatever lies beneath and whatever is in hand. A click there
    // picks the reply before anything else is tried, so the pointer says so. (Games 12 to 15.
    // Game V01 and games 1 to 9: off the view the pointer is the frame's set, its arrow,
    // whatever is in hand, and the text box's hover lights it over a reply; V01 and games 1 and 2 by hoverFrameText and
    // choosePointerByViewRows.)
    // (Games 10 and 11: while a conversation runs, the text box's hover over a reply sets the
    // pointer to 4, the arrow, lit, in place of whatever was in hand.)
    // (Games 16 to 18: no reply sets a pointer; the scene sets it each frame, over the
    // box too.)
    if (!choices_.empty() && !inventoryOpen_ && !setByRecords) {
        for (const Rect& area : choiceAreas_) {
            if (!area.contains(pointerX_, pointerY_)) continue;
            pointerKind_ = pointerArrow();
            pointerOver_ = true;
            return;
        }
    }
    // (Game 1: over the frame's map button while it is live, the pointer is hot.)
    // (Game V01's hover: its map button the same, and then its clock button, while no
    // conversation runs.)
    if (mapButtonLive()) {
        const Rect b = mapButtonRect();
        if (pointerX_ >= b.left && pointerX_ <= b.right && pointerY_ >= b.top && pointerY_ <= b.bottom) {
            pointerKind_ = pointerArrow();
            pointerOver_ = true;
            return;
        }
    }
    // (Games 1's and 2's hover: the frame's menu and help buttons light it too; game 2's clock
    // button, while no conversation runs, as game V01's.)
    if (overClockButton() || (has(Feature::frameButtonsLightPointer) && frameButtonAt() >= 0)) {
        pointerKind_ = pointerArrow();
        pointerOver_ = true;
        return;
    }
    // (Game 14: while the viewfinder is up the pointer over the view is shape 24, unlit.)
    if (cameraOpen_ && has(Feature::camera) && !inventoryOpen_ && pointerInViewport(vx, vy)) {
        pointerKind_ = 24;
        return;
    }
    // (Games 3 to 5: a turning strip off the view is the view's, see Engine::turnWay.)
    const bool offViewStrip = has(Feature::turningStripsByShape) && !movementOff_ && !arrowKeys_.on && turnWay() != 0;
    const bool inView = pointerInViewport(vx, vy) || shapeOverView;
    if (inventoryOpen_ || (!inView && !offViewStrip)) {
        // Over the game's frame and bar the pointer is the arrow; it lights up over a button or an item. With an
        // item in hand, and no pop-up open, the item stays the pointer there too, as in the original.
        pointerKind_ = pointerArrow();
        if (heldItem_ != -1 && !inventoryOpen_) pointerItem_ = heldItem_;
        // (Game 10: while the framed text box is up the bar's buttons light for nothing.)
        if (!framedBoxUp()) {
            for (const BarButton& b : boot_.buttons) pointerOver_ = pointerOver_ || b.area.contains(pointerX_, pointerY_);
        }
        if (!inventoryOpen_) pointerOver_ = pointerOver_ || overFrameInventory;
        if (inventoryOpen_) {
            const size_t shown = inventoryShown().size();
            for (size_t n = 0; n < shown && n < boot_.inventorySlots.size(); ++n) {
                pointerOver_ = pointerOver_ || boot_.inventorySlots[n].contains(pointerX_, pointerY_);
            }
            // (Games 10 and 11: the pop-up's close button and tabs light the pointer
            // when their pointer word is set.)
            if (boot_.inventoryControls.read) {
                const BootData::InventoryControls& c = boot_.inventoryControls;
                if (c.closeRead && c.close.pointerLook) pointerOver_ = pointerOver_ || c.close.area.contains(pointerX_, pointerY_);
                for (const BootData::PopupButton& b : c.tabs) pointerOver_ = pointerOver_ || (b.pointerLook && b.area.contains(pointerX_, pointerY_));
            }
        }
        return;
    }
    // While a conversation has the floor, the scene's places do not answer: the plain arrow over all of it. (Games 13,
    // 14 and 15: the pointer held below the view meanwhile.)
    // (Games 16 to 18:
    // the conversation claims no pointer and blocks nothing, so the scene's places answer as at any other time.)
    if (talking_ != nullptr && !setByRecords) {
        pointerKind_ = pointerArrow();
        return;
    }
    // (Games 16 to 18: before the plain pointer is set, while a scene change is under
    // way on any stream (its next scene made and not yet taken over), the pointer is left as it was; game 16 also while
    // no scene stands, which here is the time before the first scene, a change being asked then.)
    if (setByRecords && changePending()) {
        pointerKind_ = lastKind;
        pointerItem_ = lastItem;
        pointerOver_ = lastOver;
        pointerEdgeWay_ = lastEdge;
        return;
    }
    pointerKind_ = kPointerPlain;
    pointerItem_ = heldItem_;
    const uint32_t frames = background_ ? background_->frameCount() : 0;
    // (Games 16 and 17: the edge's turning pointer is set only while turning is on there:
    // AutoMove, or the left or the right button held; otherwise the edge sets no pointer of its own. Game 18:
    // the edges set the way the view turns but no pointer at all.)
    const bool edgeTurnAllowed = !has(Feature::edgePointerOnlyWhenTurning) || settings_.autoMove || pointerDown_ || rightDown_;
    // (Games 1 to 15: no edge with the movement setting off; games 1 and 2 nor one that does not turn; see
    // Engine::edgeTurns.)
    const bool edgeMayTurn = !(arrowKeysInPlay() && movementOff_) && edgeTurns(vx < boot_.horizontalEdge);
    // (Games 1 to 3: the mark that an item in hand was over a place that moves on, left by
    // the last frame, asks no edge way this frame; the mark is cleared here and set again below while it is so.
    // Games 4 to 9: the same mark, which asks the edges as ever and is kept through a frame they take.)
    const bool exitHeld = itemOverExit_;
    itemOverExit_ = false;
    const bool markKeepsEdges = pointerTypeTable() && !exitsShowKind3_;
    const bool edgesMarked = exitHeld && !markKeepsEdges;
    // (While that mark stands the frame takes the view's set, set 0, whatever is in hand: a place lit below shows
    // set 0's lit look, and with no place the moving-on look stays (games 4 to 9: set 0's plain look), so it holds
    // one frame after the pointer leaves the place.)
    const bool exitHeldSet0 = exitHeld && (pointerTableInSets() || pointerTypeTable());
    if (exitHeldSet0) pointerItem_ = -1;
    // (Game 1: its turning strips, see Engine::turnWay. Whichever of the eight ways they ask,
    // the pointer is the turning look (2) of the set shown: the view's, or the item's while one is in hand.)
    if (filmWindow() && !movementOff_ && !exitHeld && turnWay() != 0) {
        pointerPlayLook_ = 2;
        return;
    }
    // (Games 3 to 5: the side strips (see Engine::turnWay) in the edges' stead, with the edges' pointers; the arrow
    // keys' word set, they ask nothing.)
    const bool byStrips = has(Feature::turningStripsByShape);
    const int stripWay = byStrips && !movementOff_ && !arrowKeys_.on && !edgesMarked ? turnWay() : 0;
    const bool atEdge = byStrips ? stripWay == 1 || stripWay == 2 : vx < boot_.horizontalEdge || vx >= boot_.viewport.width() - boot_.horizontalEdge;
    const bool towardLeft = byStrips ? stripWay == 1 : vx < boot_.horizontalEdge;
    // (Games 3 to 12: with the hot spot off the view (the shape still over it), the side edges answer only from the
    // row above the view's top to the row below its bottom.)
    const bool edgeRows = !shapeOverView || boot_.viewport.contains(pointerX_, pointerY_) ||
                          (pointerY_ >= boot_.viewport.top - 1 && pointerY_ <= boot_.viewport.bottom);
    if (!filmWindow() && frames > 1 && edgeTurnAllowed && edgeMayTurn && !edgesMarked && !has(Feature::noEdgePointer) && atEdge && edgeRows) {
        if (markKeepsEdges) itemOverExit_ = exitHeld;
        // (Game 2: likewise the turning look (2) of the set shown, at either edge.)
        if (pointerTableInSets()) {
            pointerPlayLook_ = 2;
            return;
        }
        pointerKind_ = towardLeft ? pointerTurnLeft() : pointerTurnRight();
        pointerEdgeWay_ = towardLeft ? -1 : 1;
        // (Games 10 to 12: a second turning time of 77 shows the other pair of edge
        // pointers, 17 at the left and 16 at the right; the way the view turns is not changed by it.)
        if (has(Feature::otherEdgePointers) && boot_.fastMoveWord == 77) pointerKind_ = towardLeft ? 17 : 16;
        pointerItem_ = -1;
        return;
    }
    // Over the area that leaves a puzzle: the back arrow, whatever is in hand.
    for (const auto& r : records_) {
        if (!r->active || r->done) continue;
        const Rect leave = r->exitArea();
        if (leave.empty() || !leave.contains(vx, vy)) continue;
        // (A puzzle whose own pointer comes before its way out's, as the game asks it first: see partBeforeExit.
        // Game 14: every puzzle's hover asks its own parts first and its way out last, the grid
        // keypad's alone the other way round.)
        const bool partFirst = r->partBeforeExit() || (has(Feature::hoverPartsFirst) && !r->exitBeforePart());
        if (partFirst && r->partShape(vx, vy) >= 0) continue;
        // (The puzzles name the way out by the earlier games' table, where 9 turns back; from game 13 on the
        // table is laid out anew and the way out is 19, 9 being a move to the right there. Games 13 to 15:
        // the puzzles' ways out the games set themselves are 10, the way back, and none of the
        // three sets 19 (it comes only from a record's data).)
        const int32_t renumberedExit = has(Feature::exitShape10) ? 10 : 19;
        pointerKind_ = form<PointerTable>(Layout::pointerTable) == PointerTable::renumbered && r->exitShape() == 9 ? renumberedExit : r->exitShape();
        // (Games 1 and 2: a puzzle's way out shows look 3 of set 0, as a place that moves on.)
        if ((exitsShowKind3_ || pointerTableInSets()) && pointerKind_ == 9) pointerKind_ = 3;
        pointerItem_ = -1;
        pointerOver_ = r->exitLit();  // (lit, as the original's puzzles set it, unless the puzzle says not)
        // (Games 10 and 11: a way out that sets only its shape leaves "lit" as the frame's start
        // gave it; with an item in hand the frame's start leaves it as the last frame ended.)
        if (!pointerOver_ && has(Feature::exitKeepsLit) && heldItem_ != -1) pointerOver_ = lastOver;
        return;
    }
    // Over a part of a puzzle that can be worked: the shape the puzzle sets in the original, lit.
    for (const auto& r : records_) {
        if (!r->active || r->done) continue;
        int32_t shape = r->partShape(vx, vy);
        if (shape < 0) continue;
        if (r->partLightsOnly()) {
            pointerOver_ = true;
            return;
        }
        // (The puzzles name their pointers by the earlier games' table. From game 13 on it is laid out otherwise,
        // the two matched by meaning: the hands 18 and 32 (open) and 19
        // (closed) are 29 and 28, the turning pointers 20 and 21 are 25 and 26, the arrow 22 is 34, and the sliding
        // arrows up and down, 23 and 24, are 30 and 31. The sliding arrows 25 and 26 are left as they are: some
        // puzzles of these games already give the later table's 25 and 26, its turning pointers.)
        // (Games 13 to 15: the pointer setter takes a number of the game's own table as it
        // is, and a puzzle that takes the shape from its record's data passes it on as given; game 14's puzzles name
        // every shape so.)
        if (form<PointerTable>(Layout::pointerTable) == PointerTable::renumbered && !r->partShapeUntranslated() && !(has(Feature::partShapeFromData) && r->partShapeFromData())) {
            static const std::map<int32_t, int32_t> kRenumberedShape = {{18, 29}, {19, 28}, {20, 25}, {21, 26}, {22, 34}, {23, 30},
                                                              {24, 31}, {32, 29}};
            const auto renumbered = kRenumberedShape.find(shape);
            if (renumbered != kRenumberedShape.end()) shape = renumbered->second;
        }
        pointerKind_ = shape;
        pointerItem_ = -1;
        pointerOver_ = r->partLit(vx, vy);
        // (Games 1 and 2: a puzzle's pointer kind is a look of set 0: 1 lit, 3 the way out,
        // and in game 2 also 4, the ripped letter's turn.)
        if (pointerTableInSets() && shape > 0 && size_t(shape) < boot_.pointerLooks) {
            pointerKind_ = kPointerPlain;
            pointerPlayLook_ = shape;
        }
        return;
    }
    for (const auto& r : records_) {
        if (!r->active || r->done || !touches(*r, vx, vy)) continue;
        if (r->cursorPlain) return;  // (the plain arrow, or the held item's pointer, unlit)
        pointerOver_ = !r->cursorUnlit;
        if (r->cursorItem >= 0) {
            pointerItem_ = r->cursorItem;
            return;
        }
        // (Games 1 and 2: over a place that moves on (the package's "exit" types) look 3 of
        // set 0, item in hand or not; over any other place the lit look of the set shown,
        // the item's while one is in hand.)
        // (With an item in hand and no mark from the last frame, the mark is set and the item's plain look stays this
        // frame; the moving-on look comes the next.)
        if (pointerTableInSets()) {
            if (recordPointer(uint8_t(r->type)) == 3) {
                itemOverExit_ = heldItem_ != -1;
                if (itemOverExit_ && !exitHeld) {
                    pointerOver_ = false;
                    return;
                }
                pointerKind_ = 3;
                pointerItem_ = -1;
            }
            return;
        }
        bool overItem = false;
        const int32_t shape = placeShape(*r, heldItem_ != -1, overItem);
        // (Games 3 to 9: an item in hand over a place that moves on sets the mark (see above); the frame that first
        // sets it keeps the item's set: game 3 its plain look, games 4 to 9 its look of the place's type.)
        if (pointerTypeTable() && overItem && heldItem_ != -1) {
            itemOverExit_ = true;
            if (!exitHeld) {
                pointerOver_ = false;
                if (markKeepsEdges) pointerPlayLook_ = shape;
                return;
            }
        }
        // (Games 16 and 17: the pointer setter takes the place's pointer only from 0 to the
        // count of pointer kinds, 45 in both; any other but -1 is refused, the pointer left as it was, with
        // the setter's warning when DebugOutput is on, each frame it is asked. No place of either game names one.)
        if (has(Feature::programWarnings) && shape > kPointerKindsBeforeItems) {
            if (debugOutput()) {
                programWarning(fillFormList(placedText("program-error", "cursor_invalid"), {shape}, {}),
                               placedText("program-error", "cursor_module"));
            }
            return;
        }
        if (shape >= 0 && (overItem || heldItem_ == -1)) {
            pointerKind_ = shape;
            pointerItem_ = -1;
        }
        return;
    }
    if (exitHeldSet0) pointerKind_ = markKeepsEdges ? kPointerPlain : 3;
}

bool Engine::timedPlaceLive() const {
    for (const auto& r : records_) {
        if (r->active && !r->done && r->hasHotspot && r->dependencies.timedWindow()) return true;
    }
    return false;
}

std::string Engine::pointerName() const {
    const std::string what = pointerItem_ != -1 ? "item " + std::to_string(pointerItem_) : "kind " + std::to_string(pointerKind_);
    return what + (pointerOver_ ? " lit" : "");
}

void Engine::renderPointer() {
#ifdef KROL_TEST_TOOLS
    testPointer_.drawn = false;
    if (testPointerWatch_) testUnder_ = screen();
#endif
    // A screen that stands for a window of the system's shows Krolmeister's arrow in place of a pointer of the game's.
    if (systemPointerScreen()) {
        if (!pointerShown_ || pointerX_ < 0) return;
        if (panels_.loaded()) renderSystemArrow(panelScreen_, panelX_, panelY_);
        else renderSystemArrow(screen_, pointerX_, pointerY_);
        return;
    }
    // In the modern presentation the platform draws its own pointer over the scene picture (see pointerNow);
    // the game's own full screens keep the game's.
    if (modern() && (screen_now_ == Screen::Game || screen_now_ == Screen::Phone || screen_now_ == Screen::Notebook)) return;
    if (colorFade_.blind && screen_now_ == Screen::Game) return;  // (game 16: hidden while its fade goes to its color)
    // (Games 3 to 15: not drawn while a film or (7 to 15) a scene effect has left the pointer's step out; see
    // filmPointerOff.)
    if (filmPointerOffNow()) return;
    if (!pointerShown_ || pointerX_ < 0 || boot_.pointerShapes.empty() || (screen_now_ == Screen::Game && (pointerHeldByRecord() || pointerDrawnByRecord()))) return;
    const bool item = pointerItem_ != -1 && size_t(pointerItem_) < boot_.items.size();
    const size_t slot = pointerSlot();
    if (slot >= boot_.pointerShapes.size()) return;
    const std::shared_ptr<const Surface>& picture = item ? itemPointerPicture_ : pointerPicture_;
    if (!picture) return;
    const BootData::PointerShape& shape = boot_.pointerShapes[slot];
    // (Game V01: the shape's size is its stored rectangle's right - left + 1 by bottom - top + 1
    // (kept here as the source, for the pointer's place and hold), but its copy is a blit from the stored rectangle to
    // one a column and a row smaller than that size, so the stored right column and bottom row, the pointer picture's
    // grid lines, are never drawn.)
    const Rect source = has(Feature::pointerEdgesLeftOut) && shape.source.width() > 1 && shape.source.height() > 1
                            ? Rect{shape.source.left, shape.source.top, shape.source.right - 1, shape.source.bottom - 1}
                            : shape.source;
#ifdef KROL_TEST_TOOLS
    testPointer_ = {true, picture, source, (panels_.loaded() ? panelX_ : pointerX_) - shape.hotX,
                    (panels_.loaded() ? panelY_ : pointerY_) - shape.hotY};
#endif
    if (panels_.loaded()) {
        blit(panelScreen_, panelX_ - shape.hotX, panelY_ - shape.hotY, *picture, source, panelScreen_.bounds());
        return;
    }
    blit(screen_, pointerX_ - shape.hotX, pointerY_ - shape.hotY, *picture, source, screen_.bounds());
}

// Krolmeister's own arrow, 12 by 19, its hot point the tip at the top left: black edges ('#'), white inside ('o'), the
// rest left as it is ('.').
void Engine::renderSystemArrow(Surface& out, int32_t x, int32_t y) {
    static const char* const kRows[19] = {
        "#...........", "##..........", "#o#.........", "#oo#........", "#ooo#.......", "#oooo#......", "#ooooo#.....",
        "#oooooo#....", "#ooooooo#...", "#oooooooo#..", "#ooooooooo#.", "#oooooo#####", "#ooo#oo#....", "#oo#.#oo#...",
        "#o#..#oo#...", "##....#oo#..", "#.....#oo#..", ".......#oo#.", ".......###..",
    };
    for (int32_t row = 0; row < 19; ++row) {
        for (int32_t column = 0; kRows[row][column] != '\0'; ++column) {
            const char c = kRows[row][column];
            if (c == '.') continue;
            fill(out, Rect{x + column, y + row, x + column + 1, y + row + 1}, c == '#' ? rgb(0, 0, 0) : rgb(255, 255, 255));
        }
    }
}

bool Engine::pointerPictureInView(Rect& at) const {
    if (boot_.pointerShapes.empty() || boot_.pointerKinds == 0) return false;
    const size_t slot = pointerSlot();
    if (slot >= boot_.pointerShapes.size()) return false;
    const BootData::PointerShape& shape = boot_.pointerShapes[slot];
    const int32_t left = pointerX_ - shape.hotX - boot_.viewport.left, top = pointerY_ - shape.hotY - boot_.viewport.top + sceneScroll();
    at = {left, top, left + shape.source.width(), top + shape.source.height()};
    return !shape.source.empty();
}

// The shown shape's place in the table: the kind's (or the held item's) look. (Games 3 to 9:
// a kind is a type of set 0, the frame's arrow set 1's first; lit, the glass is type 1 and the arrow set 1's second,
// every other type having no lit shape of its own; an item's set is its number + 3, plain or lit.)
size_t Engine::pointerSlot() const {
    if (boot_.pointerKinds == 0) return size_t(-1);
    const bool item = pointerItem_ != -1 && size_t(pointerItem_) < boot_.items.size();
    if (pointerTypeTable() && !item) {
        const size_t kind = size_t(std::max<int32_t>(pointerKind_, 0));
        const size_t limit = boot_.pointerKinds * boot_.pointerLooks - 1;
        const bool litShape = kind == 0 || kind == size_t(pointerArrow());
        return std::min(kind + (litShape && pointerOver_ ? 1 : 0), limit);
    }
    return (item ? boot_.pointerKinds + size_t(pointerItem_) : std::min(size_t(std::max<int32_t>(pointerKind_, 0)), boot_.pointerKinds - 1)) *
               boot_.pointerLooks +
           pointerLook();
}

// (Game 10: the bead purse and the grid map center the piece in hand on the middle of the
// pointer's picture rectangle, left + (right - left) / 2 with its right the last column, likewise down.)
void Engine::pointerPictureMiddle(int32_t& x, int32_t& y) const {
    Rect at;
    if (!pointerPictureInView(at)) {
        pointerInViewport(x, y);
        return;
    }
    x = at.left + (at.width() - 1) / 2;
    y = at.top + (at.height() - 1) / 2;
}

}  // namespace krol::game
