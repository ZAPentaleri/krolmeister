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
#include "../../game/picture_files.h"

namespace krol::game {

// ── pictures of the screen, and the awards' scene pictures ───────────────

// A picture of the screen as shown, without the pointer, kept for the platform to save (game 17's and 18's P,
// games 1's to 16's F1 or P).
void Engine::takeScreenPicture() {
    const Surface& shown = withoutPointer_.width > 0 ? withoutPointer_ : (panels_.loaded() ? panelScreen_ : screen_);
    ++picturesTaken_;
    pictures_.emplace_back("Screenshot" + std::to_string(picturesTaken_), encodePng(shown));
    log("picture of the screen taken: Screenshot" + std::to_string(picturesTaken_));
}

bool Engine::keepScreenPicture(const std::string& name, const Rect& area) {
    // (The record's rectangle as read here runs one past its last column and row; the games take its right and
    // bottom as written.)
    const int32_t right = area.right - 1, bottom = area.bottom - 1;
    // (Games 13 to 15: the record's rectangle is only checked to lie on the screen,
    // nothing taken otherwise, and the record ends; the picture is 620 by 375 pixels from the view's top-left corner,
    // a JPEG of quality 80 named with a count. Games 9 to 12: a rectangle past the screen's right
    // or bottom edge is refused and the record tries again on its next run; the picture is the rectangle's own
    // (its right and bottom not included), an uncompressed 24-bit bitmap of five bits a channel, the name alone and
    // ".BMP", as the record's last byte is 0 in every one of their scenes (another value a .TGA file).)
    const bool viewForm = has(Feature::screenPictureOfView);
    Rect part;
    if (viewForm) {
        if (area.left < 0 || area.top < 0 || right > screen_.width || bottom > screen_.height) {
            log("screen picture " + name + ": its rectangle is off the screen");
            return true;
        }
        part = Rect{boot_.viewport.left, boot_.viewport.top, boot_.viewport.left + 620, boot_.viewport.top + 375}.clipped(screen_.bounds());
    } else {
        if (right > screen_.width || bottom > screen_.height) return false;
        part = Rect{area.left, area.top, right, bottom}.clipped(screen_.bounds());
    }
    if (part.empty()) return true;
    auto picture = std::make_shared<Surface>(part.width(), part.height());
    blit(*picture, 0, 0, screen_, part, picture->bounds());
    keptPictures_[lowerAscii(name)] = picture;
    log("kept a picture of the screen as " + name + " (" + std::to_string(part.width()) + " by " +
        std::to_string(part.height()) + ")");
    // (Games 9 to 15: each picture is a file in the game's own folder, which nothing in
    // the game reads back: 13 to 15 the name and a count from 0 (one run of the game), 9 to 12 the name alone, each
    // replacing the last. Here (DD-037): written only when the player chooses it for the title,
    // beside its saves, in the original's form or as PNG (AwardBook). The award screens' records are named "Award",
    // and only theirs; game 9's "Sandcastle" keepsake is written as the original writes it, recorded as no award.)
    const AwardOriginalForm form = viewForm ? AwardOriginalForm::Jpeg : AwardOriginalForm::Bitmap;
    const std::string file = viewForm ? name + std::to_string(keptPictureCount_++) : name;
    if (lowerAscii(name) != "award") {
        awards_.keepPicture(*picture, file, form);
        return true;
    }
    recordAwardScene(picture.get(), file, form);
    return true;
}

std::string Engine::awardOriginalFormName() const {
    if (has(Feature::screenPictureOfView)) return "JPEG";
    if (has(Feature::screenPictureBmp)) return "BMP";
    return "";
}

// The award screen's award recorded: under the scene's number, named by the scene's picture (the game's own name for
// the award's art), with its picture where one was taken.
void Engine::recordAwardScene(const Surface* picture, const std::string& pictureName, AwardOriginalForm form) {
    awards_.record(std::to_string(current_.scene), sceneArt_, picture, pictureName, form);
    log("award recorded: scene " + std::to_string(current_.scene) + " (" + sceneArt_ + ")");
}

}  // namespace krol::game
