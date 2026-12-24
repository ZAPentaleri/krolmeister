// Part of the Krolmeister Project (2019-2026).

// Finds game resources by name inside a package, the way the original engine
// did: a standalone CIF file wins over an archive entry of the same name.
#pragma once

#include <future>
#include <map>
#include <memory>

#include "../archive/package.h"
#include "../testaids/testhooks.h"
#include "gfx.h"

namespace krol::game {

// A picture together with where its archive entry says it belongs.
struct Picture {
    std::shared_ptr<const Surface> surface;
    Rect source, dest;
};

struct Chunk;

class Resources {
public:
    explicit Resources(std::shared_ptr<GamePackage> package);

    bool has(const std::string& name) const;
    // (Game 16) names looked up exactly as written, never without their ending (see find).
    void exactNames(bool on) { exactNames_ = on; }
    // Every entry's name, in lower case.
    std::vector<std::string> names() const {
        std::vector<std::string> out;
        for (const auto& [name, where] : index_) out.push_back(name);
        return out;
    }
    // The names of an archive's entries of one type, as the archive spells them, in its own order (none when there is
    // no such archive): games 28 to 31's script list is the main archive's scripts (type 3).
    std::vector<std::string> archiveNames(const std::string& archive, uint32_t type) const;
    // The file names (with their endings, as spelled) of the loose files in the archives' folder: game 32's script list
    // is made from its Ciftree folder's files.
    std::vector<std::string> looseNames() const;
    // A file kept beside the scripts under its own name and ending ("name.iv"), whole.
    // Empty if there is none.
    Bytes looseFile(const std::string& fileName) const;
    // The unpacked payload of a script or other entry. Throws Error if missing.
    Bytes data(const std::string& name) const;
    // The chunks of a scene's file (or another chunk file), with the records of the files its USE chunks name
    // merged in (games 14 on). Throws Error if the file is missing; an include that is missing is passed over.
    // `unopened`, when given, gets each include that could not be opened, with the file that names it.
    std::vector<Chunk> chunksWithIncludes(const std::string& name,
                                          std::vector<std::pair<std::string, std::string>>* unopened = nullptr) const;
    // A decoded picture, with key-colored pixels made transparent. Recently
    // used pictures are kept. Throws Error if missing.
    std::shared_ptr<const Surface> image(const std::string& name) { return image(name, keyed_); }
    // The same, with the key color see-through or not whatever the game's own setting (see setKeyed).
    std::shared_ptr<const Surface> image(const std::string& name, bool keyed);
    // Has decoded pictures kept up to a measure in bytes, not a count (for games that draw many in every frame).
    void setImageBudget(size_t bytes) { imageBudget_ = bytes; }
    // Whether the key color (pure green) is see-through in pictures: so in the games before the Lua engines;
    // games 22 to 25 and 01R and the first Dossier game load their pictures with no key color, their own opacity
    // alone.
    void setKeyed(bool keyed) { keyed_ = keyed; }
    // Which Bink 2 library the game ships (game 29's differs from games 30 to 32's), for its films.
    void setBink2Library(Bink2Library library) { bink2Library_ = library; }
    // (Games 3 to 5) The pixel a whole film frame that unpacks short leaves in the rest of its picture (see
    // Video::setShortFramePixel); -1: none, the rest stays as it was.
    void setShortFramePixel(int32_t pixel) { shortFramePixel_ = pixel; }
    // A flat overlay entry's (type 4) own place on the screen: the payload's last 16 bytes, left, top, right and
    // bottom (right and bottom outside). False, `place` untouched, for any other entry or none of the name.
    bool placement(const std::string& name, Rect& place) const;
    // A picture decoded fresh each time, with its placement. For animation cels.
    Picture picture(const std::string& name) const { return picture(name, keyed_); }
    // The same, with the key color see-through or not whatever the game's own setting.
    Picture picture(const std::string& name, bool keyed) const;
    // The header word of the archive of that name ("asabybd" for ASABYBD.cal) after its count (see CifTree::flags);
    // 0 if there is no such archive.
    uint16_t archiveFlags(const std::string& archive) const;
    // Opens a video from the video folder, or returns nullptr if there is none.
    std::unique_ptr<Video> video(const std::string& name) const;
    // Whether the game has a film of that name (without opening it).
    bool hasVideo(const std::string& name) const;
    // The place on the screen a Bink 2 film (a ".bk2" file) keeps in its last sixteen bytes: left, top, right and
    // bottom, each four bytes, low byte first. False for a film of another form or none of that name.
    bool filmPlace(const std::string& name, Rect& place) const;
    // A whole number the installed game's own settings file (an .ini file at the top of the installation) gives for
    // a key, as "Key=Value" on a line. False if no such file has the key.
    bool installedSetting(const std::string& key, int& value) const;
    // Whether the game has a sound of that name (without decoding it).
    bool hasSound(const std::string& name) const {
#ifdef KROL_TEST_TOOLS
        testhooks::asked("sound", name);
#endif
        return sounds_.count(lowerAscii(name)) != 0;
    }
    // The films open now, by name, oldest first (for the makers' figures).
    // The films open now, each with the frame last asked of it (for game 18's makers' figures).
    struct OpenFilm {
        std::string name;
        uint32_t frame = 0;
        bool held = false;  // held still by the record playing it
        Video* film = nullptr;  // the film itself, while it is open (to be told the palette in force)
    };
    std::vector<OpenFilm> openFilms() const;
    // The sound track of a video, or nullptr if it has none.
    std::shared_ptr<const Sound> videoSound(const std::string& name) const;
    // A video with its sound track, ready to play.
    struct ReadyVideo {
        std::unique_ptr<Video> video;
        std::shared_ptr<const Sound> sound;
    };
    // Starts making a video ready on another thread, for a clip known to come next.
    // Does nothing if one is already being made ready.
    void prepareVideo(const std::string& name);
    // The video and its sound: the one made ready if it is this one (waiting for it
    // if need be), otherwise opened now. The video is null if there is none. Throws
    // Error if it cannot be played.
    ReadyVideo readyVideo(const std::string& name);
    // Decodes a sound from the sound folder, or returns nullptr if there is none.
    std::shared_ptr<const Sound> sound(const std::string& name);
    // The first n bytes of a sound's file (all of it if shorter); empty if there is no such sound.
    Bytes soundHead(const std::string& name, size_t n) const;
    // For tests that play the game unheard and much faster than life: every sound is then a silent
    // one of the same length, decoded once and kept small, and no video is made ready ahead.
    void setSilent(bool on) { silent_ = on; }
#ifdef KROL_TEST_TOOLS
    // (Test tools, for a replay's checkpoint) The name a sound kept here goes by ("video:" and the film's for a film's
    // track), "" for one not kept here; and the sound of such a name, decoded again if need be.
    std::string soundName(const Sound* sound) const;
    std::shared_ptr<const Sound> soundNamed(const std::string& name);
#endif
    // An entry's bytes from the archive of that name ("pui_default" for PUI_Default.dat), where two archives
    // have entries of one name; empty if that archive has none of the name.
    Bytes dataFrom(const std::string& archive, const std::string& name) const;
    // Whether the entry found by that name is a standalone file (which wins over every archive).
    bool standalone(const std::string& name) const;
    // A picture from the archive of that name, where two archives have pictures of one name; null if that
    // archive has none of the name.
    std::shared_ptr<const Surface> imageFrom(const std::string& archive, const std::string& name);
    // (Game V01, the earliest form of the engine, which draws through one 256-color palette.) Puts entries [first,
    // first + count) of the palette file of that name into the palette in force; the pictures kept are let go (each is
    // matched to the palette in force as it loads, as the original's are) and every open film is told. False if there
    // is no such palette file.
    bool applyPalette(const std::string& name, unsigned first, unsigned count);
    const Palette& palette() const { return palette_; }
    // (Game V01) a whole palette put in force, as applyPalette does with a part of a file's.
    void setPalette(const Palette& palette);
    // (Game V01) a loose BMP picture through the palette in force, its pixels of the given palette index (the boot's
    // key color index) left see-through, as the original's surfaces keyed by that index are drawn. Not kept.
    std::shared_ptr<const Surface> imageKeyedByIndex(const std::string& name, uint8_t keyIndex) const;

private:
    struct Location {
        std::shared_ptr<const CifTree> tree;  // null for a standalone file
        size_t index = 0;
        std::string path;                     // of the standalone file
        bool plain = false;                   // a loose file read whole, with no CIF head (the earliest form)
    };

    const Location* find(const std::string& name) const;
    bool exactNames_ = false;
    Bytes load(const Location& where, CifEntry& entry) const;

    std::shared_ptr<GamePackage> package_;
    std::map<std::string, Location> index_;       // lower-case name -> where
    std::map<std::string, std::shared_ptr<const CifTree>> trees_;  // lower-case file name without
                                                                   // its ending -> the archive
    std::map<std::string, std::string> videos_;   // lower-case stem -> path
    std::shared_ptr<std::vector<std::shared_ptr<OpenFilm>>> openFilms_ = std::make_shared<std::vector<std::shared_ptr<OpenFilm>>>();
    std::map<std::string, std::string> sounds_;
    std::vector<std::pair<std::string, std::shared_ptr<const Surface>>> images_;  // most recent last
    size_t imageBudget_ = 0;  // bytes of pictures to keep, or 0 to keep a set count of them
    bool keyed_ = true;
    Bink2Library bink2Library_ = Bink2Library::kRevisionsFAndG;
    int32_t shortFramePixel_ = -1;  // (see setShortFramePixel)
    void trimImages();
    std::vector<std::pair<std::string, std::shared_ptr<const Sound>>> soundCache_;
    // Films are loaded whole when they open (up to a size), and the last few are kept: a frame then
    // never waits on the storage, which showed as stutter, and a person's clips are not loaded again and again.
    static constexpr uint64_t kFilmInMemory = 32u << 20, kFilmsKept = 48u << 20;
    mutable std::vector<std::pair<std::string, ReaderPtr>> filmCache_;
    ReaderPtr filmFile(const std::string& path) const;
    bool silent_ = false;
    Palette palette_;        // (game V01) the palette in force
    bool paletted_ = false;  // (game V01) a palette has been put in force: BMP pictures are drawn through it
    Image decodePicture(const CifEntry& entry, const Bytes& raw) const;
    mutable std::map<std::string, std::shared_ptr<const Sound>> silentSounds_;
    std::string preparingName_;           // lower case; empty when nothing is being made ready
    std::future<ReadyVideo> preparing_;
};

}  // namespace krol::game
