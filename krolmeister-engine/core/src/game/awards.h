// Part of the Krolmeister Project (2019-2026).

// The awards and achievements a title records, kept the same way for every title (DD-037): one book per title,
// a file beside that title's saves, written whenever an award is recorded. Each
// engine keeps its game's own behavior (its flags, its achievement ids, its award screens) and only adds the
// uniform record here. The modern view's facts list the book (docs/modern-ui-interface.md, "Awards").
#pragma once

#include <cstdint>
#include <deque>
#include <string>
#include <utility>
#include <vector>

#include "gfx.h"

namespace krol::game {

// What a title's award pictures are written as, the player's choice per title (off unless chosen): as the original
// (its own form, AwardOriginalForm), PNG of the same area, or PNG of that area made kAwardPictureScale times larger
// point for point. (Jpeg is the faithful value's name for every title, kept as the clients store it.)
enum class AwardPictures { Off = 0, Jpeg = 1, Png = 2, PngLarge = 3 };
// The original's own form of its screen files: games 13 to 15 a JPEG of quality 80 named
// with a count; games 9 to 12 an uncompressed 24-bit bitmap of five bits a channel, ".BMP", the name alone.
enum class AwardOriginalForm { Jpeg, Bitmap };
// The one factor of the large PNG: the same on every device and client (each point a square of so many points).
constexpr int kAwardPictureScale = 4;
// The original's JPEG quality (game 14).
constexpr int kAwardJpegQuality = 80;

struct Award {
    std::string id;       // the game's own id for it (an achievement's id, an award flag's award,
                          // an award scene's number)
    std::string name;     // its name or text from the game's own data
    int64_t time = 0;     // when it was first recorded, in seconds since 1970 (UTC)
    std::string picture;  // the file its picture was written to, if one was
};

class AwardBook {
public:
    // The folder the title's saves are kept in; the book is read from it and written to it. None: nothing kept.
    void setFolder(const std::string& folder);
    void setPictures(AwardPictures kind) { pictures_ = kind; }
    AwardPictures pictures() const { return pictures_; }

    // Records an award: added once (later records of the same id only refresh its picture). With a picture, and the
    // player's choice not off, its file is made, named `pictureName` and the ending of its kind, and waits for the
    // platform (takePicture).
    void record(const std::string& id, const std::string& name, const Surface* picture = nullptr, const std::string& pictureName = "",
                AwardOriginalForm form = AwardOriginalForm::Jpeg);
    // A screen file the original writes that is no award (game 9's sand castle keepsake): made as an award's picture
    // under the same choice, recorded in no book. The file's name, or "" when none is made.
    std::string keepPicture(const Surface& picture, const std::string& pictureName, AwardOriginalForm form);
    // Takes an award back, where the game itself takes it back (game 21's cleared achievement,
    // games 28 to 32's ClearAll).
    void withdraw(const std::string& id);

    const std::vector<Award>& awards() const { return awards_; }
    // The book as a JSON array of objects {id, name, time, picture}, in the order recorded.
    std::string json() const;

    // A picture file waiting for the platform to keep (the file's name and its bytes); false when none waits.
    bool takePicture(std::string& file, std::string& bytes);

private:
    void write() const;
    std::string folder_;
    AwardPictures pictures_ = AwardPictures::Off;
    std::vector<Award> awards_;
    std::deque<std::pair<std::string, std::string>> waiting_;
};

}  // namespace krol::game
